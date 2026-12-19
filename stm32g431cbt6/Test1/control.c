#include "control.h"
#include "spi1.h"
#include "pilink.h"

//=====================================================================================
//  TUNING - everything you should need to change is in this block
//=====================================================================================

//---Gyro rate loop (innermost): gyro rate error [rad/s] -> motor current command [A]---
#define RATE_KP 0.05f
#define RATE_KI 0.01f
#define RATE_KD 0.0f
#define CURRENT_LIMIT 1.0f //[A] largest current command sent to a motor board

//---Horizon / angle loop: angle error [rad] -> rate setpoint [rad/s]---
#define ANGLE_KP 0.5f
#define ANGLE_KI 0.001f
#define ANGLE_KD 0.0f
#define RATE_SETPOINT_LIMIT 2.0f //[rad/s] largest rate setpoint given to the gyro rate loop

//---Tracking loop: pixel error [pixels] -> rate command [rad/s]---
#define TRACK_KP 0.001f
#define TRACK_KI 0.00001f
#define TRACK_KD 0.0f //keep at 0, the 4kHz derivative of 200fps pixel data is spiky, use TRACK_VELOCITY_GAIN
#define TRACK_VELOCITY_GAIN 0.0f //pixel error velocity [pixels/s] -> rate command [rad/s] (feedforward)

//---Manual mode: joystick value -> rate command [rad/s]---
#define MANUAL_RATE_GAIN 0.5f

//---Complementary filter for pitch (0..1, closer to 1 trusts the gyro more)---
//time constant = CONTROL_DT * ALPHA / (1 - ALPHA) = 0.5s with these values
#define COMPLEMENTARY_ALPHA 0.9995f

//---Axis mapping and signs (set these on the bench, see notes)---
#define PITCH_GYRO_AXIS 0 //0 = x, 1 = y, 2 = z (after the remapping in main.c)
#define PITCH_GYRO_SIGN 1.0f
#define YAW_GYRO_AXIS 2
#define YAW_GYRO_SIGN 1.0f
#define ACCEL_FORWARD_AXIS 1 //axis along the camera line of sight
#define ACCEL_UP_AXIS 2 //axis pointing up when the gimbal is level
#define ACCEL_PITCH_SIGN 1.0f
#define PITCH_MOTOR_SIGN 1.0f //flip if the pitch motor makes the error grow
#define YAW_MOTOR_SIGN 1.0f //flip if the yaw motor makes the error grow

//=====================================================================================

//---Timing---
#define IMU_SAMPLE_RATE_HZ 32000.0f //ICM-40609-D output data rate (see icm40609d.c)
#define CONTROL_DIVIDER 8 //control loop runs once every 8 samples -> 4kHz
#define CONTROL_DT (CONTROL_DIVIDER / IMU_SAMPLE_RATE_HZ) //[s]
#define CONTROL_RATE_HZ (IMU_SAMPLE_RATE_HZ / CONTROL_DIVIDER) //[Hz]
#define GYRO_CALIBRATION_CYCLES 4000 //1s of control cycles at startup, keep the gimbal still

//---Sensor scaling---
//+-250dps full scale over 16 bits, converted to rad/s
#define GYRO_RAD_PER_LSB ((250.0f / 32768.0f) * (3.14159265f / 180.0f))

typedef struct
{
    float kp;
    float ki;
    float kd;
    float output_limit;
    float integral;
    float previous_error;
} pid_controller_t;

typedef struct
{
    float angle; //estimated angle [rad]
    float angle_setpoint; //angle the horizon loop holds [rad]
    pid_controller_t angle_pid; //angle error -> rate setpoint
    pid_controller_t rate_pid; //rate error -> current command
    pid_controller_t track_pid; //pixel error -> rate command
} axis_t;

static axis_t pitch;
static axis_t yaw;

static volatile uint8_t control_stopped = 0; //1 after a STOP packet, never cleared
static uint8_t frame_counter = 0;
static uint8_t last_mode = MODE_STABILIZE;

//gyro bias calibration
static uint32_t calibration_count = 0;
static float pitch_bias = 0.0f;
static float yaw_bias = 0.0f;

//sample averaging between control cycles
static int32_t accel_sum[3];
static int32_t gyro_sum[3];
static uint8_t sample_count = 0;


//---------------------------------------------------------------- small helpers

static float absolute(float value)
{

    if (value < 0.0f) return -value;
    return value;

}

static float clamp(float value, float limit)
{

    if (value > limit) return limit;
    if (value < -limit) return -limit;
    return value;

}

//atan2 approximation (no math library), error below 0.011 rad (0.6 degrees)
static float approx_atan2(float y, float x)
{

    float abs_y = absolute(y) + 1e-10f; //avoid 0/0
    float r = 0.0f;
    float angle = 0.0f;

    if (x >= 0.0f)
    {
        r = (x - abs_y) / (x + abs_y);
        angle = 0.78539816f; //pi/4
    }
    else
    {
        r = (x + abs_y) / (abs_y - x);
        angle = 2.35619449f; //3pi/4
    }

    angle += (0.1963f * r * r - 0.9817f) * r;

    if (y < 0.0f) return -angle;
    return angle;

}

static void pid_init(pid_controller_t *pid, float kp, float ki, float kd, float output_limit)
{

    pid->kp = kp;
    pid->ki = ki;
    pid->kd = kd;
    pid->output_limit = output_limit;
    pid->integral = 0.0f;
    pid->previous_error = 0.0f;

}

static void pid_reset(pid_controller_t *pid)
{

    pid->integral = 0.0f;
    pid->previous_error = 0.0f;

}

static float pid_update(pid_controller_t *pid, float error)
{

    float derivative = (error - pid->previous_error) * CONTROL_RATE_HZ;
    float output = 0.0f;

    pid->previous_error = error;
    pid->integral += error * CONTROL_DT;

    //anti windup: the integral term alone can never exceed the output limit
    if (pid->ki != 0.0f)
    {
        pid->integral = clamp(pid->integral, pid->output_limit / absolute(pid->ki));
    }

    output = (pid->kp * error) + (pid->ki * pid->integral) + (pid->kd * derivative);

    return clamp(output, pid->output_limit);

}


//---------------------------------------------------------------- chain frame

static void float_to_bytes(float value, uint8_t *bytes)
{

    uint8_t *value_bytes = (uint8_t *)&value;

    for (uint8_t i = 0; i < 4; i++)
    {
        bytes[i] = value_bytes[i];
    }

}

static void build_frame(uint8_t *frame, uint8_t type, float yaw_current, float pitch_current, uint8_t counter)
{

    uint8_t checksum = 0;

    frame[0] = CHAIN_HEADER;
    frame[1] = type;
    float_to_bytes(yaw_current, &frame[CHAIN_YAW_INDEX]);
    float_to_bytes(pitch_current, &frame[CHAIN_PITCH_INDEX]);
    frame[CHAIN_COUNTER_INDEX] = counter;

    for (uint8_t i = 0; i < CHAIN_CHECKSUM_INDEX; i++)
    {
        checksum += frame[i];
    }
    frame[CHAIN_CHECKSUM_INDEX] = checksum;

}

//hand the motor commands to the spi chain, unless a STOP has been received
static void send_commands(float yaw_current, float pitch_current)
{

    uint8_t frame[CHAIN_FRAME_LENGTH];

    frame_counter++;
    build_frame(frame, CHAIN_TYPE_RUN, yaw_current, pitch_current, frame_counter);

    //the stop check and the copy happen together, so a STOP can never be overwritten
    __disable_irq();
    if (!control_stopped)
    {
        peripheral_spi1_set_next_frame(frame);
    }
    __enable_irq();

}


//---------------------------------------------------------------- control loops

//horizon loop + gyro rate loop for one axis, returns the motor current command
static float axis_update(axis_t *axis, float rate, float rate_command, uint8_t hold_horizon)
{

    float rate_setpoint = 0.0f;

    rate_command = clamp(rate_command, RATE_SETPOINT_LIMIT);

    if (hold_horizon)
    {
        axis->angle_setpoint = 0.0f; //stabilize mode: hold the startup horizon / heading
    }
    else
    {
        axis->angle_setpoint += rate_command * CONTROL_DT; //tracking / manual move the held angle
    }

    //horizon loop gives a rate correction, the outer command is added on top (feedforward)
    rate_setpoint = pid_update(&axis->angle_pid, axis->angle_setpoint - axis->angle) + rate_command;
    rate_setpoint = clamp(rate_setpoint, RATE_SETPOINT_LIMIT);

    //gyro rate loop gives the current (torque) command
    return pid_update(&axis->rate_pid, rate_setpoint - rate);

}

static float accel_pitch_angle(const float *accel)
{

    return approx_atan2(ACCEL_PITCH_SIGN * accel[ACCEL_FORWARD_AXIS], accel[ACCEL_UP_AXIS]);

}

static void control_update(const float *gyro, const float *accel)
{

    float pitch_rate = PITCH_GYRO_SIGN * gyro[PITCH_GYRO_AXIS] * GYRO_RAD_PER_LSB;
    float yaw_rate = YAW_GYRO_SIGN * gyro[YAW_GYRO_AXIS] * GYRO_RAD_PER_LSB;
    float pitch_rate_command = 0.0f;
    float yaw_rate_command = 0.0f;
    float error_x = 0.0f;
    float error_y = 0.0f;
    float velocity_x = 0.0f;
    float velocity_y = 0.0f;
    float pitch_current = 0.0f;
    float yaw_current = 0.0f;
    uint8_t fresh = 0;
    uint8_t mode = 0;

    //after a STOP the frame stays as STOP forever
    if (control_stopped) return;

    //---startup: average the gyro while the gimbal is still to find the bias, send 0 commands
    if (calibration_count < GYRO_CALIBRATION_CYCLES)
    {
        pitch_bias += pitch_rate;
        yaw_bias += yaw_rate;
        calibration_count++;

        if (calibration_count == GYRO_CALIBRATION_CYCLES)
        {
            pitch_bias = pitch_bias / GYRO_CALIBRATION_CYCLES;
            yaw_bias = yaw_bias / GYRO_CALIBRATION_CYCLES;
            pitch.angle = accel_pitch_angle(accel); //start from the measured pitch
            yaw.angle = 0.0f; //startup heading is yaw 0
        }

        send_commands(0.0f, 0.0f);
        return;
    }

    pitch_rate -= pitch_bias;
    yaw_rate -= yaw_bias;

    //---angle estimates: complementary filter for pitch, gyro integration for yaw (no absolute reference)
    pitch.angle = COMPLEMENTARY_ALPHA * (pitch.angle + pitch_rate * CONTROL_DT) + (1.0f - COMPLEMENTARY_ALPHA) * accel_pitch_angle(accel);
    yaw.angle += yaw_rate * CONTROL_DT;

    //---outer commands from the raspberry pi
    mode = pilink_get_mode();
    fresh = pilink_get_pixel(&error_x, &error_y, &velocity_x, &velocity_y);

    if (mode != last_mode)
    {
        pid_reset(&pitch.track_pid);
        pid_reset(&yaw.track_pid);
        last_mode = mode;
    }

    if (mode == MODE_TRACK && fresh)
    {
        yaw_rate_command = pid_update(&yaw.track_pid, error_x) + TRACK_VELOCITY_GAIN * velocity_x;
        pitch_rate_command = pid_update(&pitch.track_pid, error_y) + TRACK_VELOCITY_GAIN * velocity_y;
    }
    else
    {
        //no target (or not tracking): hold where we are, forget the tracking integral
        pid_reset(&pitch.track_pid);
        pid_reset(&yaw.track_pid);
    }

    if (mode == MODE_MANUAL && fresh)
    {
        yaw_rate_command = MANUAL_RATE_GAIN * error_x;
        pitch_rate_command = MANUAL_RATE_GAIN * error_y;
    }

    //---horizon loop + gyro rate loop
    yaw_current = axis_update(&yaw, yaw_rate, yaw_rate_command, mode == MODE_STABILIZE);
    pitch_current = axis_update(&pitch, pitch_rate, pitch_rate_command, mode == MODE_STABILIZE);

    send_commands(YAW_MOTOR_SIGN * yaw_current, PITCH_MOTOR_SIGN * pitch_current);

}


//---------------------------------------------------------------- public

void control_init(void)
{

    pid_init(&pitch.rate_pid, RATE_KP, RATE_KI, RATE_KD, CURRENT_LIMIT);
    pid_init(&yaw.rate_pid, RATE_KP, RATE_KI, RATE_KD, CURRENT_LIMIT);

    pid_init(&pitch.angle_pid, ANGLE_KP, ANGLE_KI, ANGLE_KD, RATE_SETPOINT_LIMIT);
    pid_init(&yaw.angle_pid, ANGLE_KP, ANGLE_KI, ANGLE_KD, RATE_SETPOINT_LIMIT);

    pid_init(&pitch.track_pid, TRACK_KP, TRACK_KI, TRACK_KD, RATE_SETPOINT_LIMIT);
    pid_init(&yaw.track_pid, TRACK_KP, TRACK_KI, TRACK_KD, RATE_SETPOINT_LIMIT);

}

//called for every new imu sample (32kHz), runs the control loop every CONTROL_DIVIDER samples
void control_add_sample(int16_t accel_x, int16_t accel_y, int16_t accel_z, int16_t gyro_x, int16_t gyro_y, int16_t gyro_z)
{

    float accel[3];
    float gyro[3];

    accel_sum[0] += accel_x;
    accel_sum[1] += accel_y;
    accel_sum[2] += accel_z;
    gyro_sum[0] += gyro_x;
    gyro_sum[1] += gyro_y;
    gyro_sum[2] += gyro_z;
    sample_count++;

    if (sample_count < CONTROL_DIVIDER) return;

    //average of the last CONTROL_DIVIDER samples (raw units)
    for (uint8_t i = 0; i < 3; i++)
    {
        accel[i] = (float)accel_sum[i] / CONTROL_DIVIDER;
        gyro[i] = (float)gyro_sum[i] / CONTROL_DIVIDER;
        accel_sum[i] = 0;
        gyro_sum[i] = 0;
    }
    sample_count = 0;

    control_update(gyro, accel);

}

//STOP packet from the raspberry pi (called inside the usart2 interrupt)
//all commands become 0 and every following chain frame is a STOP frame
void control_emergency_stop(void)
{

    uint8_t frame[CHAIN_FRAME_LENGTH];

    build_frame(frame, CHAIN_TYPE_STOP, 0.0f, 0.0f, 0);

    __disable_irq();
    control_stopped = 1;
    peripheral_spi1_set_next_frame(frame);
    __enable_irq();

}
