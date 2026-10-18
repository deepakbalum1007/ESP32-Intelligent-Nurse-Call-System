# ESP32-Intelligent-Nurse-Call-System
Intelligent Context-Aware Nurse Call System Using ESP32
This project presents an IoT-based intelligent nurse call system designed to improve patient-to-nurse communication in healthcare environments.
The system uses ESP32 microcontrollers to establish wireless communication between patient and nurse nodes. Unlike conventional nurse call systems, it incorporates context-aware priority scoring based on patient risk level, ward type, time of day, and motion activity detected using an MPU6050 sensor.
Key Features:
- Real-time patient-to-nurse communication using Wi-Fi and HTTP.
- Context-aware priority scoring (High, Emergency, Critical).
- MPU6050-based possible fall detection with automatic emergency alerts.
- Automatic escalation of unanswered patient calls.
- Zone-based nurse preference and fallback.
- First-accept-wins nurse assignment mechanism.
- Multi-patient and multi-nurse support.
- OLED displays, LED indicators, and buzzer notifications.
- Call acknowledgment and completion tracking.
The prototype demonstrates how embedded systems and IoT technologies can support responsive and organized patient assistance workflows.
Technology Stack: ESP32, Arduino C++, Wi-Fi, HTTP, MPU6050, SSD1306 OLED, and I²C.
