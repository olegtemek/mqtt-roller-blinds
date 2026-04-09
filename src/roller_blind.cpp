#include <roller_blind.h>

RollerBlind::RollerBlind(uint8_t dir, uint8_t step, uint8_t en, uint8_t hall, unsigned long ms, long topSteps, float maxSpeed, float acceleration)
    : dirPin(dir), stepPin(step), enPin(en), hallPin(hall), timeoutMs(ms), stepsToTop(topSteps),
      stepper(AccelStepper::DRIVER, step, dir), enabled(false), currentStep(0), maxSpeed(maxSpeed), acceleration(acceleration), timeoutOccurred(false)
{
}

void RollerBlind::begin()
{
  pinMode(enPin, OUTPUT);
  disable();

  if (hallPin != 255)
    pinMode(hallPin, INPUT_PULLUP);

  stepper.setMaxSpeed(maxSpeed);
  stepper.setAcceleration(acceleration);
  preferences.begin("roller-blind", false);

  long savedPosition = preferences.getLong("position", 0);
  stepper.setCurrentPosition(savedPosition);
  currentStep = savedPosition;
  targetPosition = savedPosition;

  int percent = (stepsToTop > 0) ? (savedPosition * 100) / stepsToTop : 0;
  Serial.printf("Restored position: %ld (%d%%)\n", savedPosition, percent);
}

bool RollerBlind::isMoving()
{
  return stepper.isRunning();
}

void RollerBlind::enable()
{
  digitalWrite(enPin, LOW);
  enabled = true;
}

void RollerBlind::disable()
{
  digitalWrite(enPin, HIGH);
  enabled = false;
}

void RollerBlind::stop()
{
  currentStep = stepper.currentPosition();
  stepper.stop();
  stepper.setCurrentPosition(currentStep);
  targetPosition = currentStep;
  stepper.moveTo(targetPosition);
  savePosition();
}

void RollerBlind::savePosition()
{
  preferences.putLong("position", currentStep);
  Serial.printf("Position saved: %ld (%d%%)\n", currentStep, getPositionPercent());
}

int RollerBlind::getPositionPercent()
{
  if (stepsToTop == 0)
    return 0;

  long position = constrain(currentStep, 0, stepsToTop);
  int percent = (position * 100) / stepsToTop;
  return constrain(percent, 0, 100);
}

void RollerBlind::update()
{
  if (stepper.isRunning())
  {
    if (!enabled)
      enable();
    stepper.run();
    currentStep = stepper.currentPosition();

    if (hallPin != 255 && digitalRead(hallPin) == LOW)
    {
      stop();
      return;
    }

    if (!timeoutOccurred && millis() - moveStartTime >= timeoutMs)
    {
      Serial.println("Movement timeout!");
      timeoutOccurred = true;
      stop();
      return;
    }
  }
  else if (enabled)
  {
    currentStep = stepper.currentPosition();
    savePosition();
    disable();
  }
}

bool RollerBlind::moveToTop()
{
  enable();
  timeoutOccurred = false;
  targetPosition = stepsToTop;
  stepper.moveTo(targetPosition);
  moveStartTime = millis();
  Serial.printf("Moving to 100%% (step %ld)\n", targetPosition);
  return true;
}

bool RollerBlind::moveToZero()
{
  enable();
  timeoutOccurred = false;
  targetPosition = 0;
  stepper.moveTo(targetPosition);
  moveStartTime = millis();
  Serial.println("Moving to 0%");
  return true;
}

bool RollerBlind::moveToPercent(int percent)
{
  percent = constrain(percent, 0, 100);
  targetPosition = (stepsToTop * percent) / 100;
  enable();
  timeoutOccurred = false;
  stepper.moveTo(targetPosition);
  moveStartTime = millis();
  Serial.printf("Moving to %d%% (step %ld)\n", percent, targetPosition);
  return true;
}