# 18. Glossary

[Docs index](README.md) · [ภาษาไทย](../th/18-glossary.md)

Short, plain explanations of the words used in these guides.

| Word | What it means here |
|---|---|
| **API** | A list of web addresses (`/api/...`) a program can call to read values or press buttons on the board. See [Web API](12-web-api.md). |
| **BSP** (board support package) | Files that describe one board to ModusToolbox: pins, clocks, memory. Ours is in `bsps/`. |
| **Broker** (MQTT) | A server that passes messages between devices. The board publishes to it; your PC subscribes to it. |
| **Build** | Turning the C source into a file that can be flashed (`make build`). |
| **CapSense** | Touch buttons and a slider made of copper pads, read by a small PSoC 4 chip on the base board. |
| **Classification** | The camera model names what the whole picture shows (top-5 guesses). |
| **CM33 / CM55** | The two application processors in the PSoC Edge E84. The CM33 runs sensors and networking; the CM55 runs the screen, camera and AI. |
| **Confusion matrix** | A table that shows, for each true label, what the model guessed. A perfect model has numbers only on the diagonal. |
| **CRC** | A check number at the end of each Modbus frame; a wrong CRC means the frame was damaged. |
| **dBFS** | Sound level relative to the loudest sound the microphone can record; 0 dBFS is the maximum, quieter sounds are negative. |
| **Detection** | The camera model draws a box around each object it finds and names it. |
| **Edge AI** | Running machine learning on the device itself instead of in the cloud. |
| **Firmware** | The program that runs on the board’s microcontroller. |
| **Flash** (noun) | Memory that keeps its contents without power. The firmware and your saved settings live there. |
| **Flash** (verb) / **program** | Copying the built firmware onto the board (`make program`). |
| **FreeRTOS** | A small real-time operating system that lets the firmware run many tasks at once. |
| **Heartbeat** (`[HB]`) | A status line the board prints on the serial console every 10 seconds. |
| **I2C / I3C / SPI** | Wiring standards that connect sensors to the microcontroller. |
| **IMU** | Inertial measurement unit: accelerometer and gyroscope (here a BMI270). |
| **int8 / quantisation** | Storing a neural network with 8-bit integers instead of 32-bit floats: four times smaller and much faster on the NPU. |
| **KitProg3** | The programmer/debugger chip on the kit, reached through the USB-C port of the same name. It also carries the serial console. |
| **LittleFS** | A small file system that stores the board’s settings safely on flash. |
| **LVGL** | The graphics library that draws the touchscreen pages. |
| **MAC address** | A unique hardware number of the board’s Wi-Fi; part of it names the board’s setup network and MQTT topic. |
| **Modbus RTU** | A simple, very common protocol for industrial sensors and meters. One master (the board) asks; slaves answer. |
| **ModusToolbox** | Infineon’s free set of tools for building and flashing PSoC firmware. |
| **modus-shell** | The command window installed with ModusToolbox on Windows, where `make` works. |
| **MQTT** | A light publish/subscribe messaging protocol widely used in IoT. |
| **NPU** | Neural processing unit: a hardware accelerator for neural networks (here the Arm Ethos-U55). |
| **NTP** | A service that gives the board the correct time over the internet. |
| **Payload / JSON** | The content of a message. JSON is the text format `{"temp_c": 27.6}` used by the web API and MQTT. |
| **Rule** | An IF … THEN … instruction that the board runs by itself, set up on the web page without code. |
| **RS-485** | The two-wire electrical standard that carries Modbus RTU over long cables. |
| **Serial console** | A text window on the PC (115200 baud) where the board prints status and error messages. |
| **SoftAP / setup network** | A Wi-Fi network made by the board itself (`CUEE-E84-xxxx`), used to set it up from a phone. |
| **Telemetry** | Sensor values the board sends regularly (every few seconds) over MQTT. |
| **Topic** (MQTT) | The “address” of a message, e.g. `cuee/e84-1a2b3c/telemetry`. |
| **TLS** | Encryption for network connections (the “S” in HTTPS); used for secure MQTT on port 8883. |
| **XIP** (execute in place) | Running code straight from external flash. Because of it, the CM55 must pause while the CM33 writes to that flash ([XIP guard](10-storage-and-time.md#102-how-it-works--the-xip-guard)). |
| **YOLO** | “You Only Look Once”, a family of fast object-detection neural networks; the board runs YOLOv8n. |
