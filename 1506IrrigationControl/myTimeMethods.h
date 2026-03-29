// myTimeMethds.h

// Start of the header guard: prevents the file from being included multiple times
#ifndef MYTIMEMETHODS_H
#define MYTIMEMETHODS_H

//declare enums to handle gpio assignment
enum Relays {system,prime,vent,pump,endRelay}; //relays to operate valves and pump
enum LEDIndicators {sysLED,pumpLED,primeLED,ventLED,endLED}; //sys=Orange, pump=Green, prime=Blue, vent=Yellow
enum FlowSensors {sysSensor, ventSensor, endFlowSensor}; //these will be evaluated using pulseln() to determine PWM values
uint rachioInput;

// Function declarations (prototypes)
int doTimeDelay(int totalTime);
void gpio_callback (uint gpioPin, uint32_t event_mask);
bool measurePulseWidth(int sensorPin, int lowFlowPulse);
bool checkWaterFlow(int flowSensor);
void setGpio();

// ********************************************************
class Context;  //forward declare class to be defined later

// End of the header guard
#endif // MATHUTILS_H