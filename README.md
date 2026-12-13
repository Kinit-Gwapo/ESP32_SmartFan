# Description

# Note
This project requires you to have your own hosted Firebase Realtime Database & Firebase Webapp if you wish to use this project with your own credentials. You can even modify the webpage design by simply changing the HTML & CSS Files with ease, but you might have to understand the JavaScript files if you want to change the entire logic.

"controlLogic_Template.js" contains the template for "controlLogic.js" but does not have the Firebase API keys for security purposes. You are required to create a loginLogic.js & controlLogic.js to their respective folder location with the contents of those Templates and Firebase API keys.

## Firmware checks

Run these commands from the project root in a PlatformIO terminal.

### Static analysis

```sh
pio check -e esp32dev --fail-on-defect low --fail-on-defect medium --fail-on-defect high
```

Cppcheck analyzes the project sources with a 32-bit data model and skips SDK
package headers. The command fails on any finding. Run `pio run -e esp32dev`
to check the firmware against the actual ESP-IDF headers and compiler.

# References

#### Firebase Realtime Database & API References
- https://firebase.google.com/
- https://firebase.google.com/docs/reference/js

#### HTML - CSS - JAVASCRIPT: FUNDAMENTALS
- https://www.w3schools.com/
- https://developer.mozilla.org/en-US/
