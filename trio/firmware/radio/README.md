# OpenOPC Trio: radio program

The program for Trio's radio module (ESP32-C3-WROOM-02U). It opens the Wi-Fi network `OpenOPC-Trio` and serves one page with live results, start and stop
buttons, and the files on the memory card. [How to use it](../counter/README.md#wireless).

It only carries lines of text between the page and the [counting program](../counter), which decides what is allowed. It has no connection to the lasers or to
the control processor, and it stores nothing, not even the password.

## Build

Install [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c3/get-started/) 6.1. From this folder:

```sh
idf.py build
idf.py merge-bin
```

## Load

The program goes in over the instrument's own USB socket.

1. Send `wireless load` to the instrument's serial port and close the terminal program.
2. Within 20 seconds:
   ```sh
   esptool --chip esp32c3 --port PORT --before no-reset --after no-reset write-flash 0 build/merged-binary.bin
   ```
3. Wait 20 seconds. The instrument then takes its USB socket back.

| File | Content |
| --- | --- |
| `main/main.c` | Network, page server and serial line |
| `main/page.html` | The page. Needs nothing from the internet |
