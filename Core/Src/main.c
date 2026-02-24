#include "stm32f051x8.h"
#include "stm32f0xx_hal.h"
#include "stm32f0xx_hal_gpio.h"
#include "stm32f0xx_hal_rcc.h"

#define SENSOR ((GPIOA->IDR) & 0x07) // Read PA0-PA2
#define LIGHT  (GPIOB->ODR) // Write to PB0-PB5

void delay(void) {
  int i = 100000;
  while (i-->0) {
    asm("nop");
  }
}

/* Set timer functions */
void SysTick_Init(void) {
  SysTick->CTRL = 0; // Disable SysTick
  SysTick->LOAD = 0x00FFFFFF; // Set reload register
  SysTick->VAL = 0;          // Clear current value
  SysTick->CTRL = 0x00000005; // Enable SysTick
}

void SysTick_Wait(uint32_t delay) {
  if(delay <= 1){return;}
  SysTick->LOAD = delay - 1;
  SysTick->VAL = 0;
  while((SysTick->CTRL & 0x00010000) == 0) {}
}

void SysTick_Wait10ms(uint32_t delay) {
  uint32_t i;
  for(i = 0; i < delay; i++) {
    SysTick_Wait(480000); // Assuming 48 MHz clock, 480000 cycles = 10 ms
  }
}

void SysTick_Wait2s(uint32_t delay) {
  uint32_t i;
  for(i = 0; i < delay; i++) {
    SysTick_Wait(96000000); // Assuming 48 MHz clock, 96000000 cycles = 2 s
  }
}

/* FSM States */
struct State {
  uint32_t Out;
  uint32_t Time;
  const struct State *Next[16];
};
typedef const struct State STyp;

#define goN &FSM[0]
#define waitN &FSM[1]
#define goE &FSM[2]
#define waitE &FSM[3]
#define wait1P &FSM[4]
#define wait2P &FSM[5]
#define goP &FSM[6]
#define hurryP &FSM[7]

STyp FSM[20] = {
  {0x21, 300, {goN, waitN, goN, waitN, wait1P, wait2P, goP, hurryP}}, // North Green, East Red, Pedestrian Red
  {0x22, 50, {goE, goE, goE, goE, wait1P, wait2P, goP, hurryP}}, // North Yellow, East Red, Pedestrian Red
  {0x8C, 300, {goE, waitE, goE, waitE, wait1P, wait2P, goP, hurryP}}, // North Red, east Green, Pedestrian Red
  {0x94, 50, {goN, goN, goN, goN, wait1P, wait2P, goP, hurryP}}, // North Red, east Yellow, Pedestrian Red
  {0x64, 300, {waitN, waitN, waitE, waitE, wait1P, wait1P, wait1P, wait1P}}, // North Red, East Red, Pedestrian Green
  {0x64, 50, {waitN, waitN, waitE, waitE, wait2P, wait2P, wait2P, wait2P}}, // North red, East Red Pedestrian Green(Hurry)
  {0x64, 300, {waitN, waitN, waitE, waitE, goP, goP, goP, goP}}, // North red, East Red Pedestrian Green
  {0x24, 100, {waitN, waitN, waitE, waitE, hurryP, hurryP, hurryP, hurryP}},
  {0x21, 300, {goE, goE, goE, goE, wait1P, wait1P, wait1P, wait1P}},
  {0x22, 50, {goE, goE, goE, goE, wait2P, wait2P, wait2P, wait2P}},
  {0x8C, 300, {waitE, waitE, waitE, waitE, goP, goP, goP, goP}},
  {0x94, 50, {waitE, waitE, waitE, waitE, hurryP, hurryP, hurryP}},
  {0x64, 300, {goE, waitE, goE, waitE, wait1P, wait1P, wait1P, wait1P}},
  {0x24, 100, {goE, waitE, goE, waitE, wait2P, wait2P, wait2P, wait2P}},
  {0x21, 300, {waitE, waitN, waitE, waitN, goP, goP, goP, goP}},
  {0x22, 50, {waitE, waitN, waitE, waitN, hurryP, hurryP, hurryP, hurryP}},
  {0x8C, 300, {goN, goN, goN, goN, wait1P, wait1P, wait1P, wait1P}},
  {0x94, 50, {goN, goN, goN, goN, wait2P, wait2P, wait2P, wait2P}}, 
  {0x64, 300, {waitN, waitN, waitE, waitE, goP, goP, goP, goP}}, 
  {0x24, 100, {waitN, waitN, waitE, waitE, hurryP, hurryP, hurryP, hurryP}}
};



int main(void) {
  STyp *Pt;
  uint16_t Input;

  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /* Set input for North Button */
  GPIO_InitTypeDef GPIOA_InitStructure_North = {};
  GPIOA_InitStructure_North.Pin = GPIO_PIN_0;
  GPIOA_InitStructure_North.Mode = GPIO_MODE_INPUT;
  GPIOA_InitStructure_North.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOA, &GPIOA_InitStructure_North);

  /* Set input for East Button */
  GPIO_InitTypeDef GPIOA_InitStructure_East = {};
  GPIOA_InitStructure_East.Pin = GPIO_PIN_1;
  GPIOA_InitStructure_East.Mode = GPIO_MODE_INPUT;
  GPIOA_InitStructure_East.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOA, &GPIOA_InitStructure_East);

  /* Set input for Pedestrian Button */
  GPIO_InitTypeDef GPIOA_InitStructure_Pedestrian = {};
  GPIOA_InitStructure_Pedestrian.Pin = GPIO_PIN_2;
  GPIOA_InitStructure_Pedestrian.Mode = GPIO_MODE_INPUT;
  GPIOA_InitStructure_Pedestrian.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOA, &GPIOA_InitStructure_Pedestrian);

  /* Set output for North Red Light */
  GPIO_InitTypeDef GPIOB_InitStructure_North_Red = {};
  GPIOB_InitStructure_North_Red.Pin = GPIO_PIN_2;
  GPIOB_InitStructure_North_Red.Mode = GPIO_MODE_OUTPUT_PP;
  GPIOB_InitStructure_North_Red.Pull = GPIO_NOPULL;
  GPIOB_InitStructure_North_Red.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIOB_InitStructure_North_Red);

  /* Set output for North Yellow Light */
  GPIO_InitTypeDef GPIOB_InitStructure_North_Yellow = {};
  GPIOB_InitStructure_North_Yellow.Pin = GPIO_PIN_1;
  GPIOB_InitStructure_North_Yellow.Mode = GPIO_MODE_OUTPUT_PP;
  GPIOB_InitStructure_North_Yellow.Pull = GPIO_NOPULL;
  GPIOB_InitStructure_North_Yellow.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIOB_InitStructure_North_Yellow);

  /* Set output for North Green Light */
  GPIO_InitTypeDef GPIOB_InitStructure_North_Green = {};
  GPIOB_InitStructure_North_Green.Pin = GPIO_PIN_0;
  GPIOB_InitStructure_North_Green.Mode = GPIO_MODE_OUTPUT_PP;
  GPIOB_InitStructure_North_Green.Pull = GPIO_NOPULL;
  GPIOB_InitStructure_North_Green.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIOB_InitStructure_North_Green);

  /* Set output for East Red Light */
  GPIO_InitTypeDef GPIOB_InitStructure_East_Red = {};
  GPIOB_InitStructure_East_Red.Pin = GPIO_PIN_5;
  GPIOB_InitStructure_East_Red.Mode = GPIO_MODE_OUTPUT_PP;
  GPIOB_InitStructure_East_Red.Pull = GPIO_NOPULL;
  GPIOB_InitStructure_East_Red.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIOB_InitStructure_East_Red);

  /* Set output for East Yellow Light */
  GPIO_InitTypeDef GPIOB_InitStructure_East_Yellow = {};
  GPIOB_InitStructure_East_Yellow.Pin = GPIO_PIN_4;
  GPIOB_InitStructure_East_Yellow.Mode = GPIO_MODE_OUTPUT_PP;
  GPIOB_InitStructure_East_Yellow.Pull = GPIO_NOPULL;
  GPIOB_InitStructure_East_Yellow.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIOB_InitStructure_East_Yellow);

  /* Set output for East Green Light */
  GPIO_InitTypeDef GPIOB_InitStructure_East_Green = {};
  GPIOB_InitStructure_East_Green.Pin = GPIO_PIN_3;
  GPIOB_InitStructure_East_Green.Mode = GPIO_MODE_OUTPUT_PP;
  GPIOB_InitStructure_East_Green.Pull = GPIO_NOPULL;
  GPIOB_InitStructure_East_Green.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIOB_InitStructure_East_Green);

  /* Set output for Pedestrian Green Light */
  GPIO_InitTypeDef GPIOB_InitStructure_Pedestrian_Green = {};
  GPIOB_InitStructure_Pedestrian_Green.Pin = GPIO_PIN_6;
  GPIOB_InitStructure_Pedestrian_Green.Mode = GPIO_MODE_OUTPUT_PP;
  GPIOB_InitStructure_Pedestrian_Green.Pull = GPIO_NOPULL;
  GPIOB_InitStructure_Pedestrian_Green.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIOB_InitStructure_Pedestrian_Green);

  /* Set output for Pedestrian Red Light */
  GPIO_InitTypeDef GPIOB_InitStructure_Pedestrian_Red = {};
  GPIOB_InitStructure_Pedestrian_Red.Pin = GPIO_PIN_7;
  GPIOB_InitStructure_Pedestrian_Red.Mode = GPIO_MODE_OUTPUT_PP; 
  GPIOB_InitStructure_Pedestrian_Red.Pull = GPIO_NOPULL;
  GPIOB_InitStructure_Pedestrian_Red.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIOB_InitStructure_Pedestrian_Red);

  /* Set output for Pedestrian Hurry Light */
  GPIO_InitTypeDef GPIOB_InitStructure_Pedestrian_Hurry = {};
  GPIOB_InitStructure_Pedestrian_Hurry.Pin = GPIO_PIN_6;
  GPIOB_InitStructure_Pedestrian_Hurry.Mode = GPIO_MODE_OUTPUT_PP;
  GPIOB_InitStructure_Pedestrian_Hurry.Pull = GPIO_NOPULL;
  GPIOB_InitStructure_Pedestrian_Hurry.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOB, &GPIOB_InitStructure_Pedestrian_Hurry);

  /*Initialize timer*/
  SysTick_Init();

  Pt = goN;
  while(1) {
    LIGHT &= ~0xFF; // Clear all lights
    LIGHT |= Pt->Out; // Set lights
    SysTick_Wait10ms(Pt->Time); // Wait for the specified time
    Input = SENSOR; // Read buttons
    Pt = Pt->Next[Input]; // Transition to next state
  }
}