# ElderCare Wearable Safety Companion

A CG2028 Computer Organisation project that explores fall detection using an STM32 development board. ElderCare reads motion sensors, detects a sequence of free fall, impact, and inactivity, and alerts nearby people through an LED, OLED display, and buzzer. Optional Wi-Fi output lets users view readings in Packet Sender or review a recorded fall in ThingsBoard.

Developed by **Lim Jing Run and Lai Jia Ming**, Lab B02 Group 02. Built using **STM32CubeIDE 1.19.0**, C, and ARM assembly.

## Features

- Accelerometer and gyroscope sampling with a nominal 20 ms interval.
- An ARM assembly exponentially weighted moving average (EWMA) filter, checked against a C implementation.
- A state machine that distinguishes normal activity, a detected fall, and a severe fall after prolonged inactivity.
- LED status indicators, an OLED showing fall status and a contact number, and a buzzer for severe falls.
- A debounced B2 user button to clear the alert and resume monitoring.
- Optional UART and Packet Sender output.
- A ten-second motion recording uploaded to ThingsBoard after a severe fall, using 100 ms minimum/maximum summaries.

## Hardware

- **B-L4S5I-IOT01A STM32 Discovery board** with an STM32L4S5 MCU, onboard accelerometer, gyroscope, Wi-Fi, LED, and user button.
- USB data cable for power, programming, and debugging through ST-LINK.
- Optional Grove 0.96-inch OLED (128 x 64, SSD1315, used with the included SSD1306 library).
- Optional Grove buzzer and compatible shield or jumper connections.

| Component | Connection used by the firmware |
| --- | --- |
| OLED SCL | PB8 / Arduino D15 / I2C1 SCL |
| OLED SDA | PB9 / Arduino D14 / I2C1 SDA |
| Buzzer signal | PB2 / Arduino D8 |
| B2 user button | Onboard PC13 |

Connect the external modules' power and ground using the board/shield connections appropriate for those modules.

## Build and run

1. Clone or download this repository.
2. Open **STM32CubeIDE 1.19.0** with a fresh workspace.
3. Use **File > Import > General > Existing Projects into Workspace** and select the `CG2028_Assignment` folder. This is the main firmware project; the repository root also contains the separate EWMA test project.
4. Configure the features in `CG2028_Assignment/Core/Inc/app_config.h` before building. For a first run with just the board and UART, use:

   ```c
   #define USING_UART 1
   #define USING_PACKET_SENDER 0
   #define USING_IOT_SERVER 0
   #define USING_OLED 0
   #define USING_BUZZER 0
   ```

   Replace the existing flag values. Enable the OLED and buzzer when those modules are connected. The public configuration enables UART only. Wi-Fi, OLED, and buzzer output are disabled until you configure and enable them.

5. Connect the board's ST-LINK USB port to your computer and select **Build Project**.
6. Start **Debug As > STM32 C/C++ Application**, select the connected ST-LINK/SWD debugger, and let the IDE flash the board. Press **Resume** if execution pauses at `main`.
7. For UART output, open the board's virtual COM port in a serial terminal at **115200 baud, 8 data bits, no parity, 1 stop bit, and no flow control**.

The project build directories use the current project names. Local debug launch files are not included; create a new ST-LINK/SWD debug configuration in the IDE for your connected board.

## Using the device

Once started, the firmware monitors motion automatically.

| Status | Device response |
| --- | --- |
| Normal | Slow LED blinking; OLED shows `STATUS: OK` |
| Fall detected | Faster LED blinking; OLED shows the fall alert and contact number |
| Severe fall | Fastest LED blinking, buzzer on, and severe-fall message on the OLED |

After a confirmed fall, five seconds of continued inactivity triggers the severe-fall state. Sampling then pauses and the stored recording becomes available for upload. Press and release the blue **B2 user button** to clear the alert and resume monitoring. If using ThingsBoard, wait for the upload to finish before resetting to preserve the complete event upload.

Set the displayed contact number using `NEXT_OF_KIN_PHONE` in `app_config.h`. The public copy uses a placeholder; avoid committing a personal contact number.

## Optional Wi-Fi output

Before enabling Wi-Fi:

1. Copy `CG2028_Assignment/Core/Inc/network_config_local.example.h` to `network_config_local.h` in the same folder.
2. Fill in your own `WIFI_SSID`, `WIFI_PASSWORD`, `THINGSBOARD_TOKEN`, and Packet Sender IP address in the local copy.
3. Enable the output you need in `app_config.h`, then rebuild and flash.

The local header is ignored by Git. The example contains placeholders only. Shared port and ThingsBoard hostname settings remain in `network_config.h`. You do not need a local header for the default UART-only build.

### Packet Sender

1. Enable `USING_PACKET_SENDER` in `app_config.h`.
2. Connect your computer and board to the same reachable Wi-Fi network.
3. Set `PACKETSENDER_IP_ADDRESS` in `network_config_local.h` to your computer's local IPv4 address and `DEST_PORT_PACKETSENDER` in `network_config.h` to your chosen TCP listening port.
4. Start a TCP listener in Packet Sender on that port before starting the board. Allow the connection through your computer's firewall.

The board sends readable sensor values and fall status to the listener.

### ThingsBoard

1. Enable `USING_IOT_SERVER` in `app_config.h`.
2. Create a ThingsBoard device and set its access token as `THINGSBOARD_TOKEN` in `network_config_local.h`.
3. Set `THINGSBOARD_SERVER_NAME` and `DEST_PORT_THINGSBOARD` for an endpoint that accepts the firmware's HTTP telemetry requests.
4. Ensure the network permits DNS lookup, NTP time synchronization, and access to that endpoint.
5. Add time-series charts for `accel_min`, `accel_max`, `gyro_min`, and `gyro_max`. The uploaded data also includes `event_id`.

Uploads happen **after a severe fall**, rather than continuously during detection. This keeps the blocking network upload out of the active detection phase. UART messages report upload progress and completion. Keep personal Wi-Fi credentials and device access tokens out of commits.

## How detection works

The firmware filters all three accelerometer and gyroscope axes, combines each sensor's axes into a vector magnitude, and checks for this sequence:

1. **Free fall:** acceleration below 7 m/s² for five consecutive samples.
2. **Impact:** acceleration at least 16 m/s² and rotation at least 300 degrees/s within the configured impact window.
3. **Inactivity:** after a stabilization delay, acceleration near 9.81 m/s² and rotation at or below 30 degrees/s for 25 consecutive samples.
4. **Severe fall:** a confirmed fall followed by five seconds of continued inactivity.

Thresholds and timing are in `Core/Inc/fall_detector_config.h`. Filter settings are in `Core/Inc/app_config.h`; the current defaults are **40% for acceleration** and **25% for gyroscope readings**. These differ from some tuning values discussed in the presentation. The source uses the label `RMS`, but its calculation is the vector magnitude `sqrt(x*x + y*y + z*z)`.

## Repository layout

| Folder | Purpose |
| --- | --- |
| `CG2028_Assignment/` | Main ElderCare firmware, configuration, and drivers |
| `CG2028_Assignment_Test/` | EWMA test project comparing assembly output with C reference results |

The main application starts in `Core/Src/main.c`. Sensor processing, fall detection, recording, and network output are split into their own source files. The assembly EWMA filter is in `Core/Src/mov_avg.s`.

## EWMA tests

Import `CG2028_Assignment_Test` as a separate STM32CubeIDE project. It contains five test cases comparing the assembly EWMA filter with a C reference. Build it and use a debug configuration with semihosting enabled to see the test output. The test replaces the firmware running on the board while it executes; rebuild and flash `CG2028_Assignment` afterward to return to ElderCare.

## Contributors

- **Lim Jing Run:** assembly EWMA filter, Wi-Fi and ThingsBoard integration, OLED/I2C setup, buzzer, and B2 reset interrupt.
- **Lai Jia Ming:** literature review, testing methodology, threshold and filter tuning, fall-detection state machine, and presentation design.

The project also uses CG2028 teaching-team starter code and test scaffolding, STM32 HAL/BSP drivers, and an SSD1306 display library.
