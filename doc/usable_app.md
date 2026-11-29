# Apps and controls

I want to make user experience smooth.

First of all, I want to make buttons behavior consistent across different screens/apps.

Let's redefine the buttons (from top to the bottom):
  - Back/Cancel
    Short press - go to previous item/screen
    Long press - cancel current action
  - Next
    Short press: go the next app/screen/item.
  - Select/Save
    Short press: select, perform action
    Long press: complete current action without going to the end accepting the change.

## Apps / Screens

### Clock
Main application.
Shows the time. Also, when an alarm is set it displays the "Alarm On" indicator.

### Alarm
This screen shows the time the alarm is set to.
Press "Select" to change alarm settings: On/Off and alarm time.

### Date
Shows current date.

### Temperature
Shows

### Temperature history
Shows average temperature per hour historam over the last N hours. 

## Settings
  - Button sounds: turned off by default
  - Hourly bell: turned off by default
  - Brightness: Auto, 10%, 20%, ... 100%
  - Night mode: On/Off, Start time: 23:00, End time: 7:00
  - Temperature unit: C || F
  - Alarm Volume
  - Alarm Sound: select alarm sound


# New Features
## Night mode
In night mode the screen is turned off by default. A click of a button wakes the screen to 10% brightness
No button sounds in night mode

## Melodies
Support several alarm sounds:

## TTY interface

Mikrotik like interface

Commands:
  - buttons
    - press <NUM>: simulate pressing button number N
    - longpress <NUM>: simulate long press of a button number N
    - interactive: read key strokes
      keys 1,2,3 - mapped to buttons short press
      keys !,@,# - mapped to buttons long press
      q - exit interactive mode
  - clock
    - get: time, format (am/pm | 24), hourly bell
    - set: time, format (am/pm | 24), hourly bell
  - alarm
    - get: time, enabled, sound
    - set: time, enabled, sound
    - trigger
  - date
    - get: date
    - set: date
  - temperature
    - get: temperature, unit
    - set: unit
  - watch
    Monitor mode: print time and sensors
    q - exit monitor mode
  - settings
    - brightness: screen brightness
    - sounds
      - volume: get/set volume
      - list: list available sounds
      - play <N> : play sound N
    - nightmode
      - get: enabled, start, end
      - set: enabled, start, end
      - switch <on/off> : force turn night mode on or off
    - export
    - import
  - system
    - reboot
    - version
    - about
