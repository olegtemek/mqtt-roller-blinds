#pragma once
#include <Arduino.h>
#include <AccelStepper.h>
#include <Preferences.h>

class RollerBlind
{
private:
  uint8_t dirPin;
  uint8_t stepPin;
  uint8_t enPin;
  uint8_t hallPin;
  AccelStepper stepper;
  bool enabled;
  unsigned long timeoutMs;
  long stepsToTop;
  long currentStep;
  float maxSpeed;
  float acceleration;
  unsigned long moveStartTime;
  long targetPosition;
  bool timeoutOccurred;
  Preferences preferences;

  void savePosition();

public:
  RollerBlind(uint8_t dir, uint8_t step, uint8_t en, uint8_t hall = 255, unsigned long ms = 60000, long stepsToTop = 10000, float maxSpeed = 1000, float acceleration = 500);

  void begin();
  void calibrate();
  void enable();
  void disable();
  void update();
  bool isMoving();

  bool moveToTop();
  bool moveToZero();
  bool moveToPercent(int percent);
  void stop();
  long getCurrentStep() { return currentStep; }
  long getStepsToTop() { return stepsToTop; }
  int getPositionPercent();
  bool hasTimeoutOccurred() { return timeoutOccurred; }
  void clearTimeoutFlag() { timeoutOccurred = false; }
};