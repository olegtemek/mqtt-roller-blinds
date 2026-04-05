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

  // Открываем Preferences для чтения/записи
  preferences.begin("roller-blind", false);

  // Восстанавливаем сохраненную позицию
  long savedPosition = preferences.getLong("position", 0);

  Serial.print("Restored position from memory: ");
  Serial.println(savedPosition);

  stepper.setCurrentPosition(savedPosition);
  currentStep = savedPosition;
  targetPosition = savedPosition;
}

void RollerBlind::calibrate()
{
  enable();

  stepper.setCurrentPosition(0);
  currentStep = 0;

  Serial.println("calibrate motor done");

  disable();
}
bool RollerBlind::isMoving()
{
  return stepper.isRunning();
}

void RollerBlind::enable()
{
  Serial.println("ENABLE");
  digitalWrite(enPin, LOW);
  enabled = true;
}

void RollerBlind::disable()
{
  Serial.println("DISABLE");
  digitalWrite(enPin, HIGH);
  enabled = false;
}

void RollerBlind::stop()
{
  currentStep = stepper.currentPosition();
  Serial.print("STOP: current=");
  Serial.print(currentStep);
  Serial.print(" new target=");
  Serial.println(currentStep);

  stepper.stop();
  stepper.setCurrentPosition(currentStep);
  targetPosition = currentStep;
  stepper.moveTo(targetPosition);

  // Сохраняем позицию в энергонезависимую память
  savePosition();
}

void RollerBlind::savePosition()
{
  preferences.putLong("position", currentStep);
  Serial.print("Position saved: ");
  Serial.println(currentStep);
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

    // Проверяем таймаут только если еще не было таймаута
    if (!timeoutOccurred && millis() - moveStartTime >= timeoutMs)
    {
      Serial.println("TIMEOUT");
      timeoutOccurred = true;
      stop();
      return;
    }

    if (stepper.distanceToGo() == 0)
    {
      Serial.print("CURRENT POS: current=");
      Serial.print(stepper.currentPosition());
      Serial.print(" target=");
      Serial.println(targetPosition);
      stop();
      return;
    }
  }
  else
  {
    if (enabled)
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
  Serial.print("MOVE TO TOP: current=");
  Serial.print(stepper.currentPosition());
  Serial.print(" target=");
  Serial.print(targetPosition);
  Serial.print(" distance=");
  Serial.println(stepper.distanceToGo());
  return true;
}

bool RollerBlind::moveToZero()
{
  enable();
  timeoutOccurred = false;
  targetPosition = 0;
  stepper.moveTo(targetPosition);
  moveStartTime = millis();
  Serial.print("MOVE TO ZERO: current=");
  Serial.print(stepper.currentPosition());
  Serial.print(" target=");
  Serial.print(targetPosition);
  Serial.print(" distance=");
  Serial.println(stepper.distanceToGo());
  return true;
}

bool RollerBlind::moveToPercent(int percent)
{
  // Ограничиваем значение процента от 0 до 100
  percent = constrain(percent, 0, 100);

  // Конвертируем процент в шаги
  targetPosition = (stepsToTop * percent) / 100;

  enable();
  timeoutOccurred = false;
  stepper.moveTo(targetPosition);
  moveStartTime = millis();

  Serial.print("MOVE TO ");
  Serial.print(percent);
  Serial.print("%: current=");
  Serial.print(stepper.currentPosition());
  Serial.print(" target=");
  Serial.print(targetPosition);
  Serial.print(" distance=");
  Serial.println(stepper.distanceToGo());

  return true;
}