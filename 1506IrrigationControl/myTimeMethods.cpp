
#pragma once
#include "myTimeMethods.h" //this is found in the same directory as the main program
#include "pico/stdlib.h"
#include "pico/time.h"
#include "hardware/pwm.h"
#include "hardware/spi.h"
#include "hardware/gpio.h"

//#include <stdbool.h> should be native in c++

volatile bool rachioStatus; //variable to track controller status from interrupt
bool previousRachioStatus; //capture toggle

//pulse length in microseconds
int sysFlowPWM = 0;
int highFlowPWM = 25; //empirical for primed; flow = true
int lowFlowPWM = 150; //empirical for insufficient flow; flow = false
int waitForStableSensor = 1;
int totalTime = 0;
int sensorPin = 0;

//analog and digital pin assignments
enum Relays {system=2,prime=3,vent=4,pump=5,endRelay=6}; //relays to operate valves and pump
enum LEDIndicators {sysLED=6,pumpLED=7,primeLED=8,ventLED=9,endLED=10}; //sys=Orange, pump=Green, prime=Blue, vent=Yellow
enum FlowSensors {sysSensor=10, ventSensor=11, endFlowSensor=12}; //these will be evaluated using pulseln() to determine PWM values
int rachioInput = 12;  //pin for interrupts driven by irrigation controller

// define call back routine for time delays
int alarm_callback(alarm_id_t, void *user_data) {return 0;} // Return 0 to run once

// define interrupt routine to determine Rachio status
void gpio_callback(uint gpioPin, uint32_t event_mask){
    rachioStatus = !previousRachioStatus;
    return;
}

void setGpio(){
    //set up input and output pins on Pi Pico
    for (int i = (Relays::system); i < (Relays::endRelay); ++i) {gpio_init(i);}
    for (int i = (Relays::system); i < (Relays::endRelay); ++i) {gpio_set_dir(i,GPIO_OUT);} //set the pins for relays control
    for (int i = (LEDIndicators::sysLED); i < (LEDIndicators::endLED); ++i) {gpio_init(i);}
    for (int i = (LEDIndicators::sysLED); i < (LEDIndicators::endLED); ++i) {gpio_set_dir(i,GPIO_OUT);} //set the pins for LED control, 1 is lit
    for (int i = (FlowSensors::sysSensor); i < (FlowSensors::endFlowSensor); ++i) {gpio_init(i);} //set the pins for flowsensors
    for (int i = (FlowSensors::sysSensor); i < (FlowSensors::endFlowSensor); ++i) {gpio_set_function(i,GPIO_FUNC_PWM);} //input will be pwm signals

    gpio_init(rachioInput); // detection of irrigation controller for water schedules
    gpio_set_dir(rachioInput,GPIO_IN); //this is a int 1 LOW digital signal
    gpio_pull_down(rachioInput); //or gpio_pull_up()
    
}

int doTimeDelay(int totalTime){
    //method for time delay of 1 second repeated totalTime in seconds
    for (int i = 0; i < totalTime; ++i){
        add_alarm_in_ms(-1000,alarm_callback,NULL,false);
        }
}
  
//measure pulse width of selected flow sensor
bool measurePulseWidth(int sensorPin, int lowFlowPulse){
    int slice_num = pwm_gpio_to_slice_num(sensorPin); //there are 8 slices so we need to determine which one
    pwm_config cfg = pwm_get_default_config(); // use the default configuration in SDK
    pwm_config_set_clkdiv_mode(&cfg, PWM_DIV_B_HIGH); //set the clock divider to count high cycles
    //pwm_config_set_clkdive(&cfg, 1.f); //where f is the clock freq in MHz above assumes 125MHz which is default
    pwm_init(slice_num, &cfg, false); //initialize and disable
    pwm_set_counter(slice_num,0); //reset
    pwm_set_enabled(slice_num,true); //start counting
    sleep_us(lowFlowPulse); //empirial, 150uS is estimated low flow
    pwm_set_enabled(slice_num,false); //stop counting
    bool highFlow = 0;
    int numberHighCycles = pwm_get_counter(slice_num);
    if (numberHighCycles > 2){highFlow = 1;}
    return highFlow;
}

bool checkWaterFlow(int flowSensor){
        bool firstSample = measurePulseWidth(flowSensor, lowFlowPWM);
        doTimeDelay(waitForStableSensor);
        bool sampleAgain = measurePulseWidth(flowSensor, lowFlowPWM);
        // consistent water flow out of vent means intake pipe is full of water
        bool waterFlow = 0;
        if (firstSample && sampleAgain) {waterFlow = 1;}
        return waterFlow;
}
