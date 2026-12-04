#include <SPI.h>

const int CSN_PIN = 10;
SPISettings mt6816Settings(1000000, MSBFIRST, SPI_MODE3); // CPOL=1, CPHA=1

uint8_t readReg(uint8_t addr) {
  SPI.beginTransaction(mt6816Settings);
  digitalWrite(CSN_PIN, LOW);
  delayMicroseconds(1);
  SPI.transfer(0x80 | (addr & 0x7F));
  uint8_t val = SPI.transfer(0x00);
  delayMicroseconds(1);
  digitalWrite(CSN_PIN, HIGH);
  SPI.endTransaction();
  return val;
}

void setup() {
  Serial.begin(115200);
  pinMode(CSN_PIN, OUTPUT);
  digitalWrite(CSN_PIN, HIGH);
  SPI.begin();
}

void loop() {
  uint8_t msb = readReg(0x03);
  uint8_t lsb = readReg(0x04);
  uint16_t raw16 = ((uint16_t)msb << 8) | lsb;

  if (raw16 == 0x0000 || raw16 == 0xFFFF) {
    Serial.println("ERROR: No response (check VDD/GND/MISO/CSN/SCK)");
  } else if (__builtin_parity(raw16) != 0) {
    Serial.print("PARITY ERROR: raw16=0x");
    Serial.println(raw16, HEX);
  } else {
    bool noMag = (lsb & 0x02) != 0;
    uint16_t angle14 = raw16 >> 2; // 0..16383
    float deg = (angle14 * 360.0f) / 16384.0f;

    Serial.print("OK | Raw: ");
    Serial.print(angle14);
    Serial.print(" | Angle: ");
    Serial.print(deg, 2);
    Serial.print(" deg | Mag: ");
    Serial.println(noMag ? "WEAK/MISSING" : "OK");
  }

  delay(100);
}