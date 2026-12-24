# Solar Panel Auto Cleaner

Sprays and wipes a solar panel when its voltage is low even though there is enough sunlight.

**Board:** ESP32 Dev Module

## Photos

![Solar Panel Auto Cleaner photo](images/photo.png)

## Circuit diagram

![Solar Panel Auto Cleaner circuit diagram](images/circuit.png)

## How it works

- Low panel voltage in good light suggests the panel is dirty, so cleaning starts.
- The pump sprays water, then two motors move the wiper down and up three times.
- Limit switches mark the top and bottom positions.
- A web page shows the status and has manual buttons.

## Wiring

| Part | Part pin | GPIO |
|---|---|---|
| Panel voltage divider | Output | 35 |
| LDR light sensor | Output | 33 |
| Left motor driver | IN1 / IN2 | 19 / 18 |
| Right motor driver | IN1 / IN2 | 17 / 16 |
| Water pump relay | IN | 14 |
| Top limit switch | Signal | 27 |
| Bottom limit switch | Signal | 26 |

Also connect power and ground for every part.

## Libraries

Use the esp32 board package by Espressif, version 3.x.

Install these from the Arduino Library Manager:

- ESP Async WebServer (ESP32Async)
- Async TCP (ESP32Async)

## Setup

1. Open [`solar-panel-auto-cleaner.ino`](solar-panel-auto-cleaner.ino) in the Arduino IDE and choose the board.
2. Replace these values in the code with your own:
   - `YOUR_WIFI_NAME`
   - `YOUR_WIFI_PASSWORD`
   - `YOUR_API_KEY`
   - `http://YOUR_SERVER/post-esp-data.php`
   - `YOUR_LOCATION`
3. Upload the sketch and open the Serial Monitor to check that it starts.
