/************************** 
   +++++++ Moved to Pi Pico /2/20/2026. ++++++

 Irrigation Water/Prime System:  Latest version with smart pointers and pass by value 
                                 Adapting to Arduino libraries and compiler.
   The system is enabled with the Rachio Controller.   Rachio manages schedules, water times, and zones.

   The Rachio Controller output is monitored by interrupt and is
   toggled to provide a start and stop signal.  Once a 1 is detected, the system enables relays and LEDs 
   to indicate a move from Standby to the Water state(pump, pumpLED, system, systemLED). 

     --> Standby --> Water with Rachio on --> Water --> Prime with low sys flow or Standby with
                                                        Rachio off
                     Prime --> Water with vent flow or Standby with Rachio off 

   Water flow is monitored in the main line (system) for lack of flow after a wait time.
   Below a minimum flow indicates the pump cannot build pressure and needs to be primed.
   The system will toggle from Water to Prime states. Water relays and LEDs are shut down, Prime relays and
     LEDs are enabled (prime, primeLED, vent, ventLED).  This action allows City water into the pump intake pipe.
   The water flow out of the vent valve is monitored.   The pump is primed when the flow is above a maximum
    flow level.  Note, a mechanical setup differentiates between air and water flow and is not monitored by
    the system.

   Error control should monitor the number of Water-Prime toggles and how long between toggles.  The system should
   go into Standby if switching too many times during one Rachio schedule or if there is toggling in too short
   of time.
   Error control should evaluate how long City water is used for priming.  It should be shut off and system returned to
   Standby after prescribed time.

   HARDWARE:

   Pins are setup for the Raspberry Pi Pico processor.   All are digital pins.  These are defined by enum class to 
   provide outputs to drive relays and LEDs and inputs for the two flow sensors.  Relays control the valves and
   the pump relay.   The flow sensors are a pulse-width-modulated signal with decreasing pulse width for
   increasing flow rate.

   Pin 12 is set as a vector1 interrupt which is detected with a CHANGE in the Rachio output.  
   The rachioStatus = 1 prompts a state change from Standby to Water.  On the next interrupt, rachioStatus 
   toggles to 0.   A previousRachioInput = 1 means Standy is to be enacted.
*/

// need to sort these out so they are not included more than once
#pragma once
#include <memory> // For std::unique_ptr
#include <stdio.h>
#include "pico/stdlib.h"
#include "myTimeMethods.h"
#include "hardware/gpio.h"

//all times are in seconds, the waitFor**** are calls to the delayTime method to do 1 second alarms
int waitForPumpPressure = 120;
int waitForPrime = 240;
int waitForVent = 60;

//for evaluating total time spent priming, 10 minutes by empirical
int maxCummulativePrimeTime = 600;  //in seconds
int cummulativePrimeTime = 0; // in seconds

//in milliseconds from boot and net difference
long startTimeThisPrimeCycle = 0;
long currentTimeThisPrimeCycle =0;
unsigned long currentPrimeDuration = 0;

//to determine Rachio status
int rachioStatus = 0;
int previousRachioStatus = 0;

//these define error limits where prime cycle is not working
int allowedPrimeCycles = 3;
int numberOfPrimeCycles = 0;
bool waterFlowing = 0;


// Abstract base class for all states
class State {
public:
    virtual void startUp(Context& context) = 0;
    virtual void shutDown(Context& context) = 0;
    virtual void updateState(Context& context) = 0;
    virtual void printState() const = 0;
    virtual ~State() = default;  
};

// Concrete State classes
class Water : public State {
public:
    void startUp(Context& context) override; // Defined after Context
    void shutDown(Context& context) override; // Defined after Context
    void updateState(Context& context) override; // Defined after Context
    void printState() const override {
        printf("Current State: Water.\n");
    }
};

class Prime : public State {
public:
    void startUp(Context& context) override; // Defined after Context
    void shutDown(Context& context) override; // Defined after Context
    void updateState(Context& context) override; // Defined after Context
    void printState() const override {
         printf("Current State: Prime.\n");
    }
};

class Standby: public State {
public:
    void startUp(Context& context) override; // Defined after Context
    void shutDown(Context& context) override; // Defined after Context
    void updateState(Context& context) override; // Defined after Context
    void printState() const override {
         printf("Current State: Standby.\n");
    }
};

// Context class that manages the current state
class Context {
private:
    std::unique_ptr<State> currentState;

public:
    Context(std::unique_ptr<State> initialState) : currentState(std::move(initialState)) {
        if (currentState) {
            currentState->startUp(*this);
        }
    }
    void changeState(std::unique_ptr<State> maybeNewState) {
        if (currentState) {
            currentState->shutDown(*this);
        }
        currentState = std::move(maybeNewState);
        if (currentState) {
            currentState->startUp(*this);
        }
    }
    void processEvent() {
        if (currentState) {
            currentState->updateState(*this);
        }
    }
     void printCurrentState() const { //used to confirm transitions, set simple triggers in state
                                      // method implementations
        currentState->printState();
    }
};

//********************************* Implementation of states: Water, Prime, Standby
void Water::startUp(Context& context) {
    printf("Entering Water.\n");
    //
    
    gpio_put((Relays::vent), 1);  // put vent valve open
    gpio_put((LEDIndicators::ventLED),1);
    doTimeDelay(waitForPrime);  // could add flow measurement instead
    gpio_put((Relays::vent), 0);
      // close vent and start pump and open system valve
    gpio_put((Relays::pump), 1);
    gpio_put((LEDIndicators::pumpLED),1);
    gpio_put((Relays::system),1);
    gpio_put((LEDIndicators::sysLED),1);
    doTimeDelay(waitForPumpPressure);  //wait for pressure to be built, otherwise it would immediately detect low flow
}

void Water::shutDown(Context& context) {
    printf("Exiting Water.\n");
    //relays, LED's, off
    for(int i = (Relays::system); i < (Relays::endRelay); ++i){gpio_put(i,0);} 
    for(int i = (LEDIndicators::sysLED); i < (LEDIndicators::endLED); ++i){gpio_put(i,0);} 
}
void Water::updateState(Context& context){ 
    //system flow, Rachio toggled off
    if (previousRachioStatus){ //then an interrupt sent rachioStatus false 
        printf("Controller Off. Go to Standby.\n");
        context.changeState(std::make_unique<Standby>());
        //when controller goes back on, rachioStatus is set to true
    }
    else{
        waterFlowing = checkWaterFlow(FlowSensors::sysSensor);  //Check for water flow
        // need to prime if low flow
        if (!waterFlowing) {
            printf("Low system flow, Go to Prime.\n");
            context.changeState(std::make_unique<Prime>());
        }
        else return;  //stay in Water state
    }
}
//*********************************** 
void Prime::startUp(Context& context) {
    printf("Entering Prime.\n");
    //prime valve and LED on
    gpio_put((Relays::prime),1);
    gpio_put(LEDIndicators::primeLED,1);
    doTimeDelay(waitForPrime);
    //vent valve and LED on
    gpio_put((Relays::vent),1);
    gpio_put((LEDIndicators::ventLED),1);

    //get a time stamp in milliseconds
    long startTimeThisPrimeCycle = to_ms_since_boot(get_absolute_time());
}
void Prime::shutDown(Context& context) {
    printf("Exiting Prime.\n");
    //everything off
    for(int i = (Relays::system); i < (Relays::endRelay); ++i){gpio_put(i,0);};
    for(int i = (LEDIndicators::sysLED); i < (LEDIndicators::endLED); ++i){gpio_put(i,0);};   
}
void Prime::updateState(Context& context){
    //Rachio controller still on?
    if (previousRachioStatus){ //toggled to 0 with interrupt
        printf("Controller Off. Go to Standby.\n");
        context.changeState(std::make_unique<Standby>());
    }
    // if controller is on, make sure priming has not exceeded a maximum number of trys
    if (!previousRachioStatus & (numberOfPrimeCycles >= allowedPrimeCycles)){
        printf("Exceeded Number of Prime Cycles. Go to Standby.\n");
        context.changeState(std::make_unique<Standby>());
        numberOfPrimeCycles = 0;
    }
    else{
        waterFlowing = checkWaterFlow(FlowSensors::ventSensor);  //Check for water flow
        // consistent water flow out of vent means intake pipe is full of water
        if (waterFlowing) {
            printf("Prime Successful. Vent flow OK. Go to Water.\n");
            context.changeState(std::make_unique<Water>());
        }
        //stay in Prime if less than maximum cummulative Prime time
        else {  
            unsigned long currentTimeThisPrimeCycle = to_ms_since_boot(get_absolute_time());
            long thisCyclePrimeTime = (currentTimeThisPrimeCycle - startTimeThisPrimeCycle)/1000; //express in seconds
            cummulativePrimeTime = cummulativePrimeTime + thisCyclePrimeTime;
            if (cummulativePrimeTime >= maxCummulativePrimeTime){
                printf("Exceeded maximum cummlative Prime time.  Go to Standby.\n");
                context.changeState(std::make_unique<Standby>());
             startTimeThisPrimeCycle = 0;
                //here need to probe rachioStatus to get the next interrupt to set rachioStatus correctly
                //then need to properly determine what happens in Standby::updateState
            }              
        }     
    }
    return; //stay in Prime state
}   
//************************************
void Standby::startUp(Context& context){
    printf("Enter Standby.\n");
    //everything off check for standby led
    for(int i = (Relays::system); i < (Relays::endRelay); ++i){gpio_put(i,0);} 
    for(int i = (LEDIndicators::sysLED); i < (LEDIndicators::endLED); ++i){gpio_put(i,0);}
    
}
void Standby::shutDown(Context& context){
    return; //nothing required   
}
void Standby::updateState(Context& context){
    // Rachio toggles on
    if (rachioStatus){
        previousRachioStatus = 1; //next interrupt means Rachio controller is done
        printf("Controller On. Go to Water.\n");
        context.changeState(std::make_unique<Water>());      
    }
    else {
        printf("Controller Off, Stay in Standby.\n");   
    }
    return;      
}
//************************************
int main() {
    stdio_init_all();  //intiate all io
    printf("Irrigation Controller\n");
    setGpio();
    gpio_set_irq_enabled_with_callback(rachioInput,
        GPIO_IRQ_EDGE_FALL|GPIO_IRQ_EDGE_RISE,
        true,
        &gpio_callback); // interrupt for Rachio signal, detects any logic change
    struct repeating_timer timer;  //stucture the timer for delays

    Context fsm(std::make_unique<Standby>()); //initialization to Standby
    // once in Standby, just need to loop to transition based on events

    while (1){
        fsm.processEvent();
        fsm.printCurrentState();
    }
    return 0;
}