// Recycling conveyor: IR sensor sees an object, TCS3200 reads its color,
// servo gate turns to the matching bin.

#include <Servo.h>
#include <math.h>

// IR sensor (Flying Fish)
const byte IR_PIN = 2;
const int IR_DETECTED_STATE = LOW;  // mine reads LOW when it sees something
int lastIRState = -1;

// color sensor
const byte S0 = 4;
const byte S1 = 5;
const byte S2 = 6;
const byte S3 = 7;
const byte COLOR_OUT = 8;

const unsigned long DIM_PULSE = 80000;  // all pulses above this = weak reading
const byte SAMPLES = 8;

// belt motor on L298N channel A
const byte ENA = 11;  // PWM pin
const byte IN1 = 10;
const byte IN2 = 9;
const byte MOTOR_SPEED = 200;  // out of 255

// gate servo
const byte SERVO_PIN = 3;
const int SERVO_HOME = 0;
Servo gateServo;

const unsigned long SCAN_SETTLE_MS = 80;  // let the object get under the sensor
const unsigned long SERVO_MOVE_MS = 300;
const unsigned long SERVO_RETURN_MS = 300;

bool routingActive = false;  // true while the gate is holding for an object
int currentTargetAngle = SERVO_HOME;

void motorOnForward(byte speedVal = MOTOR_SPEED) {
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);
  analogWrite(ENA, speedVal);
}

// average a few readings since a single one jumps around
unsigned long readPulseAvg(byte samples = SAMPLES) {
  unsigned long sum = 0;
  for (byte i = 0; i < samples; i++) {
    unsigned long p = pulseIn(COLOR_OUT, LOW, 100000);  // 100 ms timeout
    if (p == 0) p = 100000;  // timed out, count it as very dim
    sum += p;
  }
  return sum / samples;
}

// S2 and S3 pick which color filter the sensor uses
unsigned long readRedPulse() {
  digitalWrite(S2, LOW);
  digitalWrite(S3, LOW);
  delay(3);
  return readPulseAvg();
}

unsigned long readBluePulse() {
  digitalWrite(S2, LOW);
  digitalWrite(S3, HIGH);
  delay(3);
  return readPulseAvg();
}

unsigned long readGreenPulse() {
  digitalWrite(S2, HIGH);
  digitalWrite(S3, HIGH);
  delay(3);
  return readPulseAvg();
}

String classifyColor(unsigned long rPulse, unsigned long gPulse, unsigned long bPulse) {
  // shorter pulse means more of that color, so flip them
  float rI = 1.0 / (float)rPulse;
  float gI = 1.0 / (float)gPulse;
  float bI = 1.0 / (float)bPulse;

  float sum = rI + gI + bI;
  if (sum <= 0.0) return "NEITHER";

  // use each color's share so brightness matters less
  float rN = rI / sum;
  float gN = gI / sum;
  float bN = bI / sum;

  // dim readings get looser limits
  bool dimCase = (rPulse > DIM_PULSE && gPulse > DIM_PULSE && bPulse > DIM_PULSE);

  // yellow is lots of red and green, not much blue
  float blueMax = dimCase ? 0.34 : 0.28;
  float rgMin = dimCase ? 0.28 : 0.32;
  float rgClose = dimCase ? 0.22 : 0.14;
  if (bN <= blueMax && rN >= rgMin && gN >= rgMin && fabs(rN - gN) <= rgClose) {
    return "YELLOW";
  }

  // red or blue has to beat the other two by a bit
  float winGap = dimCase ? 0.03 : 0.06;
  if (rN >= gN + winGap && rN >= bN + winGap) return "RED";
  if (bN >= rN + winGap && bN >= gN + winGap) return "BLUE";

  return "NEITHER";
}

int angleForColor(const String &color) {
  if (color == "RED") return 45;
  if (color == "BLUE") return 90;
  if (color == "YELLOW") return 135;
  return 180;  // anything else
}

void setup() {
  Serial.begin(9600);

  pinMode(IR_PIN, INPUT);

  pinMode(S0, OUTPUT);
  pinMode(S1, OUTPUT);
  pinMode(S2, OUTPUT);
  pinMode(S3, OUTPUT);
  pinMode(COLOR_OUT, INPUT);

  // 20% frequency scaling
  digitalWrite(S0, HIGH);
  digitalWrite(S1, LOW);

  pinMode(ENA, OUTPUT);
  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);

  gateServo.attach(SERVO_PIN);
  gateServo.write(SERVO_HOME);
  delay(500);

  motorOnForward();
  Serial.println("Belt running. Waiting for objects.");
}

void loop() {
  motorOnForward();  // belt never stops

  int irState = digitalRead(IR_PIN);
  if (irState != lastIRState) {  // only print when it changes
    lastIRState = irState;
    Serial.print("IR = ");
    Serial.println(irState);
  }

  bool detected = (irState == IR_DETECTED_STATE);

  // keep the gate where it is until the object leaves the IR sensor
  if (routingActive) {
    if (!detected) {
      gateServo.write(SERVO_HOME);
      delay(SERVO_RETURN_MS);

      routingActive = false;
      currentTargetAngle = SERVO_HOME;
      Serial.println("Object gone, servo back to 0");
    }
    delay(10);
    return;
  }

  if (detected) {
    delay(SCAN_SETTLE_MS);

    // scan once per object
    unsigned long rP = readRedPulse();
    unsigned long gP = readGreenPulse();
    unsigned long bP = readBluePulse();
    String color = classifyColor(rP, gP, bP);

    Serial.print("Rpulse=");
    Serial.print(rP);
    Serial.print(" Gpulse=");
    Serial.print(gP);
    Serial.print(" Bpulse=");
    Serial.print(bP);
    Serial.print(" => ");
    Serial.println(color);

    currentTargetAngle = angleForColor(color);
    gateServo.write(currentTargetAngle);
    delay(SERVO_MOVE_MS);

    routingActive = true;
    Serial.print("Servo to ");
    Serial.print(currentTargetAngle);
    Serial.println(" (waiting for object to leave)");
  }

  delay(10);
}
