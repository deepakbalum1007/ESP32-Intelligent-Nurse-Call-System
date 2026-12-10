# ESP32 Intelligent Context-Aware Nurse Call System

An ESP32-based IoT prototype for patient-to-nurse communication with context-aware alert prioritisation, zone awareness, acknowledgement, and escalation.

## Architecture

- **Patient nodes:** initiate calls and provide patient/bed context.
- **Nurse nodes:** receive alerts, present status, accept calls, and acknowledge completion.
- **Wireless link:** Wi-Fi with HTTP-based communication in the prototype.
- **Local interface:** SSD1306 OLED, buttons, LEDs, and buzzer.
- **Motion input:** MPU6050-based activity/fall-event sensing as described in the project.

## Repository structure

```text
.
├── docs/                    # Project report and design documentation
└── firmware/
    ├── nurse_node/          # Nurse-station ESP32 firmware variants
    └── patient_node/        # Patient/bed ESP32 firmware variants
```

## Firmware

The `.ino` files are retained as separate revisions/configurations. Their filenames are intentionally preserved so that previous working variants are not confused with one another.

Open a firmware sketch in Arduino IDE, select the appropriate ESP32 board and port, install the libraries used by that sketch, configure the Wi-Fi credentials and node identifiers, then compile and upload to the corresponding hardware.

Libraries referenced by the firmware include:

- WiFi and HTTPClient (ESP32 Arduino core)
- Wire
- Adafruit GFX Library
- Adafruit SSD1306

## Important security and deployment notes

- Do not commit real Wi-Fi passwords, API keys, or other credentials. Use local configuration or a secrets mechanism.
- Replace demonstration network settings before deployment.
- This is an educational prototype, not a certified medical device. It must not be used for real clinical monitoring or emergency response without formal safety engineering, validation, and regulatory approval.

## License

See [LICENSE](LICENSE).