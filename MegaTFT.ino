#include <UTFT.h>               // ไลบรารีจอ TFT
#include <URTouch.h>            // ไลบรารีทัชสกรีน
#include "HX711.h"              // ไลบรารีโหลดเซลล์ HX711

// ===== ประกาศฟอนต์ของ UTFT =====
extern uint8_t SmallFont[];     // ฟอนต์ขนาดเล็ก
extern uint8_t BigFont[];       // ฟอนต์ขนาดกลาง

// ===== สร้างอ็อบเจ็กต์จอ TFT (ปรับตามไลบรารี/โมดูลของคุณ) =====
UTFT myGLCD(SSD1963_800480, 38, 39, 40, 41);  // จอ SSD1963 800x480 สำหรับ MEGA

// ===== สร้างอ็อบเจ็กต์ทัชสกรีน (ปรับพินตามโมดูลของคุณ) =====
URTouch myTouch(6, 5, 4, 3, 2);              // พินทัชสำหรับ URTouch

// ===== อ็อบเจ็กต์ HX711 =====
#define HX711_DOUT  22           // พิน DOUT ของ HX711
#define HX711_SCK   23           // พิน SCK ของ HX711
HX711 scale;                     // อ็อบเจ็กต์โหลดเซลล์

// ===== พิน L298N (มอเตอร์ 12VDC) =====
const int MOTOR_EN  = 7;         // พิน ENA/ENB ใช้ PWM คุมความเร็ว
const int MOTOR_IN1 = 8;         // พิน IN1 มอเตอร์
const int MOTOR_IN2 = 9;         // พิน IN2 มอเตอร์

// ===== ค่าคงที่หน้าจอ =====
const int TFT_W = 800;           // ความกว้างจอ 800 พิกเซล
const int TFT_H = 480;           // ความสูงจอ 480 พิกเซล

// ===== โครงสร้างปุ่มบนหน้าจอ =====
struct Button {                  // โครงสร้างเก็บข้อมูลปุ่ม
  int x;                         // ตำแหน่ง X ปุ่ม
  int y;                         // ตำแหน่ง Y ปุ่ม
  int w;                         // ความกว้างปุ่ม
  int h;                         // ความสูงปุ่ม
  const char* label;             // ข้อความบนปุ่ม
};

// ===== กำหนดปุ่มทั้ง 4 =====
Button btnSetZero = {  40, 380, 160, 80, "SET ZERO" };  // ปุ่ม Set Zero
Button btnDec     = { 240, 380, 160, 80, "- WT"     };  // ปุ่มลดน้ำหนักเป้าหมาย
Button btnInc     = { 440, 380, 160, 80, "+ WT"     };  // ปุ่มเพิ่มน้ำหนักเป้าหมาย
Button btnStart   = { 640, 380, 160, 80, "START"   };  // ปุ่ม Start/Stop

// ===== ตัวแปรสำหรับโหลดเซลล์และควบคุมน้ำหนัก =====
float calibration_factor = -7050.0;   // ค่าคาลิเบรต (ต้องไปปรับตามโหลดเซลล์จริง)
float currentWeight = 0.0f;           // น้ำหนักปัจจุบัน
float targetWeight  = 50.0f;          // น้ำหนักเป้าหมายเริ่มต้น (เช่น 50 กรัม)
float stepWeight    = 5.0f;           // น้ำหนักที่เพิ่ม/ลดต่อการกดหนึ่งครั้ง

// ===== ตัวแปรควบคุมมอเตอร์ =====
bool motorRunning = false;            // สถานะมอเตอร์กำลังทำงานหรือไม่
int motorPWM = 255;                   // ค่าความเร็วมอเตอร์ (0-255)

// ===== ตัวแปรเวลาในการอ่านเซนเซอร์ และอัปเดตจอ =====
unsigned long lastReadMs   = 0;       // เวลาอ่านโหลดเซลล์ครั้งล่าสุด
unsigned long lastRedrawMs = 0;       // เวลาอัปเดตค่าบนจอครั้งล่าสุด
const unsigned long READ_INTERVAL_MS   = 200;   // อ่านโหลดเซลล์ทุก 200 ms
const unsigned long REDRAW_INTERVAL_MS = 300;   // วาดค่าบนจอทุก 300 ms

// ===== ตำแหน่งพื้นที่แสดงค่าน้ำหนักบนจอ =====
const int WEIGHT_AREA_X = 40;         // เริ่ม X พื้นที่แสดงน้ำหนัก
const int WEIGHT_AREA_Y = 60;         // เริ่ม Y พื้นที่แสดงน้ำหนัก
const int WEIGHT_AREA_W = 720;        // ความกว้างพื้นที่แสดงน้ำหนัก
const int WEIGHT_AREA_H = 200;        // ความสูงพื้นที่แสดงน้ำหนัก

// ===== ฟังก์ชันกำหนดมอเตอร์ ON/OFF =====
void updateMotor() {                  // ฟังก์ชันอัปเดตสถานะมอเตอร์
  if (motorRunning) {                 // ถ้ามอเตอร์ต้องทำงาน
    digitalWrite(MOTOR_IN1, HIGH);    // ตั้งทิศทางมอเตอร์
    digitalWrite(MOTOR_IN2, LOW);     // ตั้งทิศทางมอเตอร์
    analogWrite(MOTOR_EN, motorPWM);  // ใส่ PWM ให้มอเตอร์
  } else {                            // ถ้ามอเตอร์ต้องหยุด
    digitalWrite(MOTOR_IN1, LOW);     // ปิด IN1
    digitalWrite(MOTOR_IN2, LOW);     // ปิด IN2
    analogWrite(MOTOR_EN, 0);         // PWM เป็น 0 หยุดมอเตอร์
  }
}

// ===== ฟังก์ชันวาดปุ่ม =====
void drawButton(Button &btn, const char* text, bool filled) {  // ฟังก์ชันวาดปุ่ม
  if (filled) {                            // ถ้าต้องการปุ่มแบบทึบ (กดอยู่)
    myGLCD.setColor(0, 120, 200);         // ตั้งสีปุ่มทึบ
    myGLCD.fillRoundRect(btn.x, btn.y, btn.x + btn.w, btn.y + btn.h);  // วาดสี่เหลี่ยมโค้ง
    myGLCD.setColor(255, 255, 255);       // ตั้งสีขอบ/ตัวอักษรสีขาว
    myGLCD.drawRoundRect(btn.x, btn.y, btn.x + btn.w, btn.y + btn.h);  // วาดขอบ
  } else {                                 // ถ้าปุ่มปกติยังไม่กด
    myGLCD.setColor(0, 80, 150);          // สีพื้นหลังปุ่ม
    myGLCD.fillRoundRect(btn.x, btn.y, btn.x + btn.w, btn.y + btn.h);  // วาดปุ่ม
    myGLCD.setColor(255, 255, 255);       // สีขอบ/ตัวอักษรขาว
    myGLCD.drawRoundRect(btn.x, btn.y, btn.x + btn.w, btn.y + btn.h);  // วาดขอบ
  }

  myGLCD.setBackColor(0, 80, 150);        // ตั้งสีพื้นหลังข้อความบนปุ่ม
  myGLCD.setColor(255, 255, 255);         // ตั้งสีตัวอักษร
  myGLCD.setFont(BigFont);                // ใช้ฟอนต์ใหญ่
  int textLen = strlen(text);             // ความยาวข้อความ
  int charW = 16;                         // กะคร่าวๆ ว่าตัวอักษรกว้าง ~16 พิกเซล (สำหรับ BigFont)
  int textPixW = textLen * charW;         // ความกว้างข้อความโดยประมาณ
  int tx = btn.x + (btn.w - textPixW) / 2; // คำนวณ X ให้อยู่กลางปุ่ม
  int ty = btn.y + (btn.h - 24) / 2;      // กะ Y ให้อยู่กลางปุ่ม
  myGLCD.print((char*)text, tx, ty);      // พิมพ์ข้อความบนปุ่ม
}

// ===== ฟังก์ชันเช็คว่าจุดสัมผัสอยู่ในปุ่มหรือไม่ =====
bool isInside(Button &btn, int x, int y) {   // ฟังก์ชันตรวจว่าทัชโดนในปุ่มไหม
  return (x >= btn.x && x <= (btn.x + btn.w) && y >= btn.y && y <= (btn.y + btn.h)); // เงื่อนไขอยู่ในกรอบปุ่ม
}

// ===== ฟังก์ชันวาด UI คงที่ =====
void drawStaticUI() {                 // ฟังก์ชันวาดหน้าจอหลัก
  myGLCD.clrScr();                    // ล้างหน้าจอทั้งจอ

  // พื้นหลังด้านบน
  myGLCD.setColor(10, 40, 80);        // สีพื้นด้านบน
  myGLCD.fillRect(0, 0, TFT_W - 1, 40); // แถบบนสุด

  myGLCD.setColor(255, 255, 255);     // สีตัวอักษรขาว
  myGLCD.setBackColor(10, 40, 80);    // สีพื้นหลังข้อความ
  myGLCD.setFont(BigFont);            // ฟอนต์ใหญ่
  myGLCD.print("BLOOD SHAKER CONTROL", CENTER, 10);  // ข้อความหัวเรื่อง

  // กรอบแสดงน้ำหนัก
  myGLCD.setColor(200, 200, 200);     // สีกรอบ
  myGLCD.drawRect(WEIGHT_AREA_X, WEIGHT_AREA_Y, WEIGHT_AREA_X + WEIGHT_AREA_W, WEIGHT_AREA_Y + WEIGHT_AREA_H); // กรอบน้ำหนัก

  // Label Current / Target / Motor
  myGLCD.setFont(SmallFont);          // ใช้ฟอนต์เล็กสำหรับ label
  myGLCD.setBackColor(0, 0, 0);       // พื้นหลัง label สีดำ
  myGLCD.setColor(255, 255, 0);       // สีเหลืองสำหรับหัว label
  myGLCD.print("Current Weight (g)", WEIGHT_AREA_X + 20, WEIGHT_AREA_Y + 20);  // ชื่อค่าน้ำหนักปัจจุบัน
  myGLCD.print("Target Weight  (g)", WEIGHT_AREA_X + 20, WEIGHT_AREA_Y + 80);  // ชื่อค่าน้ำหนักเป้าหมาย
  myGLCD.print("Motor Status",        WEIGHT_AREA_X + 20, WEIGHT_AREA_Y + 140); // ชื่อสถานะมอเตอร์

  // วาดปุ่มทั้ง 4
  drawButton(btnSetZero, btnSetZero.label, false);  // วาดปุ่ม Set Zero
  drawButton(btnDec,     btnDec.label,     false);  // วาดปุ่มลดน้ำหนัก
  drawButton(btnInc,     btnInc.label,     false);  // วาดปุ่มเพิ่มน้ำหนัก
  drawButton(btnStart,   btnStart.label,   false);  // วาดปุ่ม Start/Stop

  // วาดค่าตัวเลขครั้งแรก
  myGLCD.setFont(BigFont);            // ใช้ฟอนต์ใหญ่สำหรับตัวเลข
}

// ===== ฟังก์ชันอัปเดตตัวเลขบนจอ =====
void drawValues() {                   // ฟังก์ชันวาดค่าตัวเลขน้ำหนัก/สถานะ
  // ลบพื้นที่ตัวเลขเก่า (current weight)
  myGLCD.setColor(0, 0, 0);           // พื้นหลังดำ
  myGLCD.fillRect(WEIGHT_AREA_X + 350, WEIGHT_AREA_Y + 10,
                  WEIGHT_AREA_X + WEIGHT_AREA_W - 20, WEIGHT_AREA_Y + 60); // เคลียร์พื้นที่ค่าน้ำหนักปัจจุบัน

  // ลบพื้นที่ตัวเลขเก่า (target weight)
  myGLCD.fillRect(WEIGHT_AREA_X + 350, WEIGHT_AREA_Y + 70,
                  WEIGHT_AREA_X + WEIGHT_AREA_W - 20, WEIGHT_AREA_Y + 120); // เคลียร์พื้นที่ค่าน้ำหนักเป้าหมาย

  // ลบพื้นที่ตัวหนังสือสถานะมอเตอร์
  myGLCD.fillRect(WEIGHT_AREA_X + 350, WEIGHT_AREA_Y + 130,
                  WEIGHT_AREA_X + WEIGHT_AREA_W - 20, WEIGHT_AREA_Y + 180); // เคลียร์พื้นที่แสดงมอเตอร์

  // ตั้งค่าฟอนต์และสีตัวเลข
  myGLCD.setFont(BigFont);            // ฟอนต์ใหญ่
  myGLCD.setColor(0, 255, 0);         // สีเขียวสำหรับน้ำหนักปัจจุบัน
  myGLCD.setBackColor(0, 0, 0);       // พื้นหลังดำ

  // แปลงตัวเลขน้ำหนักปัจจุบันเป็นสตริง
  char bufCurr[16];                   // บัฟเฟอร์สำหรับน้ำหนักปัจจุบัน
  dtostrf(currentWeight, 7, 2, bufCurr); // แปลง float -> string 2 ตำแหน่งทศนิยม
  myGLCD.print(bufCurr, WEIGHT_AREA_X + 360, WEIGHT_AREA_Y + 20);  // พิมพ์น้ำหนักปัจจุบัน

  // น้ำหนักเป้าหมาย
  myGLCD.setColor(0, 200, 255);       // สีฟ้าสำหรับเป้าหมาย
  char bufTarget[16];                 // บัฟเฟอร์เป้าหมาย
  dtostrf(targetWeight, 7, 2, bufTarget); // แปลง float -> string
  myGLCD.print(bufTarget, WEIGHT_AREA_X + 360, WEIGHT_AREA_Y + 80); // พิมพ์เป้าหมาย

  // สถานะมอเตอร์
  myGLCD.setColor(255, 255, 255);     // ตัวอักษรสีขาว
  if (motorRunning) {                 // ถ้ามอเตอร์กำลังทำงาน
    myGLCD.print("RUNNING", WEIGHT_AREA_X + 360, WEIGHT_AREA_Y + 140); // ข้อความ RUNNING
  } else {                            // ถ้ามอเตอร์หยุด
    myGLCD.print("STOPPED", WEIGHT_AREA_X + 360, WEIGHT_AREA_Y + 140); // ข้อความ STOPPED
  }

  // อัปเดตปุ่ม START/STOP ให้ตรงสถานะ
  if (motorRunning) {                 // ถ้ามอเตอร์กำลัง RUN
    drawButton(btnStart, "STOP", false); // เปลี่ยนปุ่มให้เขียน STOP
  } else {                            // ถ้ามอเตอร์หยุด
    drawButton(btnStart, "START", false); // เปลี่ยนปุ่มให้เขียน START
  }
}

// ===== ฟังก์ชันอ่านน้ำหนักจาก HX711 =====
void readWeight() {                  // ฟังก์ชันอ่านค่าน้ำหนักจากโหลดเซลล์
  if (scale.is_ready()) {           // ถ้า HX711 พร้อมอ่าน
    currentWeight = scale.get_units(5);  // อ่านค่าเฉลี่ย 5 ครั้ง
  } else {                          // ถ้าไม่พร้อม
    // ไม่ทำอะไร ปล่อยให้ค่าเดิมอยู่เหมือนเดิม
  }
}

// ===== ฟังก์ชันประมวลผลการกดปุ่มจากทัชสกรีน =====
void handleTouch() {                 // ฟังก์ชันตรวจสอบการสัมผัสหน้าจอ
  if (!myTouch.dataAvailable()) {    // ถ้าไม่มีการแตะหน้าจอ
    return;                          // ออกจากฟังก์ชัน
  }

  myTouch.read();                    // อ่านค่าทัช
  int x = myTouch.getX();            // อ่านตำแหน่ง X
  int y = myTouch.getY();            // อ่านตำแหน่ง Y

  if (x == -1 || y == -1) {          // ถ้าอ่านไม่ได้ (บางทีเป็น -1)
    return;                          // ออก
  }

  // ทดสอบว่ากดโดนปุ่มไหน
  if (isInside(btnSetZero, x, y)) {  // ถ้าแตะปุ่ม Set Zero
    drawButton(btnSetZero, btnSetZero.label, true); // วาดเป็นปุ่มกด
    delay(120);                      // หน่วงให้เห็นเอฟเฟกต์
    drawButton(btnSetZero, btnSetZero.label, false); // วาดกลับ
    scale.tare();                    // เซตเป็นศูนย์ (tare)
    currentWeight = 0.0f;            // เคลียร์ตัวแปรในซอฟต์แวร์
    Serial.println("Set Zero pressed (tare)."); // Debug Serial
  }
  else if (isInside(btnDec, x, y)) { // ถ้าแตะปุ่มลดน้ำหนัก
    drawButton(btnDec, btnDec.label, true);   // แสดงปุ่มกด
    delay(120);                      // หน่วง
    drawButton(btnDec, btnDec.label, false);  // วาดกลับ
    targetWeight -= stepWeight;      // ลดเป้าหมาย
    if (targetWeight < 0) targetWeight = 0;  // ไม่ให้ต่ำกว่า 0
    Serial.print("Target - step = "); Serial.println(targetWeight); // Debug
  }
  else if (isInside(btnInc, x, y)) { // ถ้าแตะปุ่มเพิ่มน้ำหนัก
    drawButton(btnInc, btnInc.label, true);   // แสดงปุ่มกด
    delay(120);                      // หน่วง
    drawButton(btnInc, btnInc.label, false);  // วาดกลับ
    targetWeight += stepWeight;      // เพิ่มเป้าหมาย
    Serial.print("Target + step = "); Serial.println(targetWeight); // Debug
  }
  else if (isInside(btnStart, x, y)) { // ถ้าแตะปุ่ม Start/Stop
    drawButton(btnStart, motorRunning ? "STOP" : "START", true); // วาดเอฟเฟกต์กด
    delay(120);                      // หน่วง
    motorRunning = !motorRunning;    // สลับสถานะ RUN/STOP
    updateMotor();                   // สั่งมอเตอร์ตามสถานะใหม่
    drawValues();                    // อัปเดตข้อความบนจอ
    Serial.print("MotorRunning = "); Serial.println(motorRunning ? "ON" : "OFF"); // Debug
  }
}

// ===== setup() =====
void setup() {                       // ฟังก์ชันเริ่มต้น
  Serial.begin(115200);             // เปิด Serial Monitor สำหรับ debug

  // ตั้งค่าพินมอเตอร์
  pinMode(MOTOR_EN, OUTPUT);        // พิน EN ใช้ PWM
  pinMode(MOTOR_IN1, OUTPUT);       // พิน IN1
  pinMode(MOTOR_IN2, OUTPUT);       // พิน IN2
  motorRunning = false;             // เริ่มต้นมอเตอร์หยุด
  updateMotor();                    // ส่งค่าหยุดไปที่ L298N

  // เริ่มต้น HX711
  scale.begin(HX711_DOUT, HX711_SCK); // กำหนดพิน DOUT, SCK ให้ HX711
  scale.set_scale(calibration_factor); // ใส่ค่าแคลิเบรต
  scale.tare();                      // ตั้งน้ำหนักเริ่มต้นเป็น 0

  // เริ่มต้นจอ TFT
  myGLCD.InitLCD();                 // เริ่มต้นจอ
  myGLCD.clrScr();                  // ล้างหน้าจอ

  // เริ่มต้นทัชสกรีน
  myTouch.InitTouch();              // เริ่มต้นทัช
  myTouch.setPrecision(PREC_MEDIUM); // ตั้งความละเอียดการทัช

  // วาด UI คงที่
  drawStaticUI();                   // วาดกรอบ/ปุ่มพื้นฐาน
  drawValues();                     // แสดงค่าเริ่มต้นบนจอ

  Serial.println("Blood Shaker UI ready."); // แจ้งใน Serial ว่าพร้อมแล้ว
}

// ===== loop() =====
void loop() {                        // ลูปหลักของโปรแกรม
  unsigned long now = millis();     // เวลา ณ ปัจจุบัน

  // อ่านโหลดเซลล์เป็นช่วงๆ
  if (now - lastReadMs >= READ_INTERVAL_MS) {  // ถ้าถึงเวลาต้องอ่าน
    lastReadMs = now;               // อัปเดตเวลาครั้งล่าสุด
    readWeight();                   // อ่านค่าน้ำหนัก
    Serial.print("Weight = ");      // Debug แสดงน้ำหนัก
    Serial.println(currentWeight);  // พิมพ์ค่าน้ำหนัก
  }

  // อัปเดตตัวเลขบนจอเป็นช่วงๆ
  if (now - lastRedrawMs >= REDRAW_INTERVAL_MS) { // ถ้าถึงเวลาต้อง redraw
    lastRedrawMs = now;            // อัปเดตเวลา
    drawValues();                  // วาดค่าปัจจุบันบนหน้าจอ
  }

  // ถ้ามอเตอร์กำลัง RUN และน้ำหนักถึงเป้าหมายแล้วให้หยุด
  if (motorRunning && currentWeight >= targetWeight && targetWeight > 0) { // เงื่อนไขหยุดอัตโนมัติ
    motorRunning = false;          // ปิดสถานะรัน
    updateMotor();                 // หยุดมอเตอร์จริง
    drawValues();                  // อัปเดตข้อความ STOPPED
    Serial.println("Target reached. Motor stopped."); // Debug
  }

  // ตรวจทัชหน้าจอ
  handleTouch();                   // ตรวจว่ามีการกดปุ่มใดหรือไม่
}
