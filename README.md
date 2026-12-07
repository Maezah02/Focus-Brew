
# Focus & Brew ☕📚

## About

Focus & Brew is a study timer designed to help students stay focused while taking meaningful breaks. I wanted to create something that combines the Pomodoro technique with AI and real-time weather information to suggest activities during study breaks. The device uses a rotating pencil and coffee cup to show when it is time to study or take a break.

## Demo

<p align="center">
  <img src="focus-brew-demo.gif" alt="Focus & Brew Demo">
</p>

## Materials Needed

- LILYGO ESP32 T-Display
- Servo motor
- Jumper wires
- USB cable
- 3D-printed pencil and coffee cup attachment
- 3D-printed enclosure
- Wi-Fi connection

## How to Make It

1. Connect the servo motor to the ESP32 using jumper wires. Connect the servo signal wire to GPIO 26.
2. Download the Arduino code from this repository and open it in the Arduino IDE.
3. Install the TFT_eSPI, Arduino_JSON, and ESP32Servo libraries. Make sure TFT_eSPI is configured for your display.
4. Set up a Cloudflare Worker using the JavaScript code in this repository and store your Gemini API key as a secret named `GEMINI_API_KEY`.
5. Update the Arduino code with your Wi-Fi information and Cloudflare Worker URL.
6. Upload the code to your ESP32.
7. Attach the 3D-printed pencil and coffee cup to the servo motor and assemble the device.

## How to Use It

- **Left button:** Press to start or pause the study timer.
- **Right button:** Press during a break to get another AI activity recommendation. Hold for two seconds to reset the current timer.
- **Study time:** The pencil indicates a 25-minute study session.
- **Break time:** The coffee cup indicates a 5-minute break or a 15-minute break after four study sessions.
- **AI recommendations:** The device suggests activities based on the current weather, temperature, and break duration.

## More Information

Visit my [blog](https://maria-meets-hardware.mta2152.chatgpt.site/projects/project-4) to learn more about the design process of Focus & Brew.
