#include <Arduino.h>
#include <WiFi.h>

// --- LED 핀 설정 ---
#define GREEN_LED_PIN 2
#define RED_LED_PIN 4
#define GREEN_LED_CHANNEL 2
#define RED_LED_CHANNEL 3

// --- Wi-Fi 설정 (★★★★★ 실제 핫스팟 정보로 입력 ★★★★★) ---
const char* ssid = "HotSpotTest";
const char* password = "testcode";
WiFiServer server(8080);
WiFiClient client;

// --- 진동 모터 설정 ---
const int leftMotorPin = 10;
const int rightMotorPin = 11;
const int pwmChannelLeft = 0;
const int pwmChannelRight = 1;
const int pwmFrequency = 5000;
const int pwmResolution = 8;

// ▼▼▼ 수정된 코드 (앱에서 설정 가능한 진동 값) ▼▼▼
// 이 값들은 앱에서 CONF_WARN, CONF_VOICE 명령어로 덮어쓰기 됩니다.
int warnPwmLeft = 200;    // 경고 진동 (좌) 기본값
int warnPwmRight = 200;   // 경고 진동 (우) 기본값
int voicePwmLeft = 100;     // 음성 진동 (좌) 기본값
int voicePwmRight = 100;  // 음성 진동 (우) 기본값
// ▲▲▲ 수정된 코드 ▲▲▲

// --- 마이크 및 샘플링 설정 ---
const int ADC_PIN = A0;
const int SAMPLE_RATE = 10000; // 16000 -> 10000 (하드웨어 한계에 맞춤)
const long SAMPLING_PERIOD_US = 1000000L / SAMPLE_RATE; // 100µs
const int BUFFER_SAMPLES = 2048; // (0.2048초 분량)

int16_t sampleBuffer[BUFFER_SAMPLES];
int sampleCount = 0;
bool isAudioPaused = false;
// --- 시간 및 상태 변수 ---
unsigned long lastBlinkTime = 0;
unsigned long lastSampleTime = 0;
bool ledState = false;
char command_buffer[64];
int command_buffer_index = 0;

void connectToWifi() {
  Serial.print("Connecting to WiFi: ");
  Serial.println(ssid);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    ledcWrite(RED_LED_CHANNEL, 128);
    delay(250);
    ledcWrite(RED_LED_CHANNEL, 0);
    delay(250);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected successfully!");
  Serial.print("ESP32 IP address: ");
  Serial.println(WiFi.localIP());
}

// ▼▼▼ 수정된 코드 (음성 알림용 패턴) ▼▼▼
// (이름 변경: triggerVibrationRight -> triggerVibrationVoice)
// 설정된 voicePwmLeft, voicePwmRight 값을 사용
void triggerVibrationVoice() {
  Serial.println("Voice pattern triggered!");
  
  // 설정된 값으로 PWM 출력
  ledcWrite(pwmChannelLeft, voicePwmLeft);
  ledcWrite(pwmChannelRight, voicePwmRight);
  
  delay(300); // 0.3초간 한 번 길게 울림
  
  // PWM 정지
  ledcWrite(pwmChannelLeft, 0);
  ledcWrite(pwmChannelRight, 0);
}
// ▲▲▲ 수정된 코드 ▲▲▲

// ▼▼▼ 수정된 코드 (경고 알림용 패턴) ▼▼▼
// (이름 변경: triggerVibrationBoth -> triggerVibrationWarning)
// 설정된 warnPwmLeft, warnPwmRight 값을 사용
void triggerVibrationWarning() {
  Serial.println("Warning pattern triggered for ALERT!");

  // 강-약 패턴으로 두 번 울림
  ledcWrite(pwmChannelLeft, warnPwmLeft);
  ledcWrite(pwmChannelRight, warnPwmRight);
  delay(150);
  ledcWrite(pwmChannelLeft, 0);
  ledcWrite(pwmChannelRight, 0);
  delay(100);
  ledcWrite(pwmChannelLeft, warnPwmLeft);
  ledcWrite(pwmChannelRight, warnPwmRight);
  delay(150);
  ledcWrite(pwmChannelLeft, 0);
  ledcWrite(pwmChannelRight, 0);
}
// ▲▲▲ 수정된 코드 ▲▲▲

// ▼▼▼ 수정된 코드 (새로운 명령어 처리 로직) ▼▼▼
// 수신된 명령을 처리하는 함수
void processCommand(String cmd) {
  cmd.trim();
  if (cmd.length() == 0) return;

  Serial.print("Received command <- ");
  Serial.println(cmd);

  // 1. 오디오 일시정지/재개
  if (cmd == "PAUSE_AUDIO") {
    Serial.println("Audio sampling PAUSED");
    isAudioPaused = true;
  } else if (cmd == "RESUME_AUDIO") {
    Serial.println("Audio sampling RESUMED");
    isAudioPaused = false;
  } 
  
  // 2. 진동 패턴 실행
  else if (cmd == "VIB_PATTERN:WARNING") {
    triggerVibrationWarning();
  } else if (cmd == "VIB_PATTERN:VOICE") {
    triggerVibrationVoice();
  } 
  
  // 3. 진동 설정 값 변경 (예: "CONF_WARN:255,255")
  else if (cmd.startsWith("CONF_WARN:")) {
    String args = cmd.substring(10); // "255,255"
    int commaIndex = args.indexOf(',');
    if (commaIndex != -1) {
      warnPwmLeft = args.substring(0, commaIndex).toInt();
      warnPwmRight = args.substring(commaIndex + 1).toInt();
      // 값 범위 제한 (0-255)
      warnPwmLeft = constrain(warnPwmLeft, 0, 255);
      warnPwmRight = constrain(warnPwmRight, 0, 255);
      Serial.println("Warning vibration config updated!");
    }
  } 
  // 4. 음성 설정 값 변경 (예: "CONF_VOICE:0,180")
  else if (cmd.startsWith("CONF_VOICE:")) {
    String args = cmd.substring(11); // "0,180"
    int commaIndex = args.indexOf(',');
    if (commaIndex != -1) {
      voicePwmLeft = args.substring(0, commaIndex).toInt();
      voicePwmRight = args.substring(commaIndex + 1).toInt();
      // 값 범위 제한 (0-255)
      voicePwmLeft = constrain(voicePwmLeft, 0, 255);
      voicePwmRight = constrain(voicePwmRight, 0, 255);
      Serial.println("Voice vibration config updated!");
    }
  }
}
// ▲▲▲ 수정된 코드 ▲▲▲

void setup() {
  Serial.begin(115200);
 
  ledcSetup(pwmChannelLeft, pwmFrequency, pwmResolution);
  ledcAttachPin(leftMotorPin, pwmChannelLeft);
  ledcSetup(pwmChannelRight, pwmFrequency, pwmResolution);
  ledcAttachPin(rightMotorPin, pwmChannelRight);
  ledcSetup(GREEN_LED_CHANNEL, 5000, 8);
  ledcAttachPin(GREEN_LED_PIN, GREEN_LED_CHANNEL);
  ledcSetup(RED_LED_CHANNEL, 5000, 8);
  ledcAttachPin(RED_LED_PIN, RED_LED_CHANNEL);

  pinMode(ADC_PIN, INPUT);
  analogReadResolution(12);
 
  connectToWifi();
  server.begin();
  Serial.println("TCP server started. Waiting for a client...");
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("\nWiFi connection lost. Reconnecting...");
    client.stop();
    connectToWifi();
    return;
  }

  if (client.connected()) {
    if (millis() - lastBlinkTime > 500) {
      lastBlinkTime = millis();
      ledState = !ledState;
      ledcWrite(GREEN_LED_CHANNEL, ledState ? 128 : 0);
      ledcWrite(RED_LED_CHANNEL, 0);
    }

    // 클라이언트로부터 명령어 수신 (이 부분은 항상 실행되어야 함)
    while (client.available()) {
      char c = client.read();
      if (c == '\n' || c == '\r') {
        if (command_buffer_index > 0) {
          command_buffer[command_buffer_index] = '\0';
          processCommand(String(command_buffer));
          command_buffer_index = 0;
        }
      } else if (command_buffer_index < sizeof(command_buffer) - 1) {
        command_buffer[command_buffer_index++] = c;
      }
    }

    if (!isAudioPaused) {
      // --- 오디오가 '일시정지' 상태가 아닐 때만 샘플링 및 전송 ---
      if (micros() - lastSampleTime >= SAMPLING_PERIOD_US) {
        lastSampleTime += SAMPLING_PERIOD_US;
        if (sampleCount < BUFFER_SAMPLES) {
          sampleBuffer[sampleCount++] = (int16_t)((analogRead(ADC_PIN) - 2048) * 8);
        }
      }
     
      if (sampleCount >= BUFFER_SAMPLES) {
        if(client.connected()) {
          // (2048 * 2 = 4096 바이트 전송)
          client.write((uint8_t*)sampleBuffer, BUFFER_SAMPLES * sizeof(int16_t));
        }
        sampleCount = 0;
      }
    } else {
      // --- 오디오가 '일시정지' 상태일 때 ---
      sampleCount = 0;
      delay(10);
    }

  } else {
    if (millis() - lastBlinkTime > 250) {
      lastBlinkTime = millis();
      ledState = !ledState;
      ledcWrite(RED_LED_CHANNEL, ledState ? 128 : 0);
      ledcWrite(GREEN_LED_CHANNEL, 0);
    }
   
    client = server.available();
    if (client) {
      Serial.println("\n>>> Client connected!");
      command_buffer_index = 0;
      // ▼▼▼ 수정된 코드 (클라이언트 연결 시, PAUSE/RESUME 재전송) ▼▼▼
      // 앱이 재연결되었을 수 있으므로, 현재 오디오 상태를 다시 알려줌
      if (isAudioPaused) {
        processCommand("PAUSE_AUDIO");
      } else {
        processCommand("RESUME_AUDIO");
      }
      // ▲▲▲ 수정된 코드 ▲▲▲
    }
  }
}