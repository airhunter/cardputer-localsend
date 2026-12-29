# LocalSend for Cardputer ADV

**English** · [简体中文](README.zh-CN.md)

An unofficial [LocalSend](https://github.com/localsend/localsend) client for the **M5Stack Cardputer ADV**. Send files from a microSD card to a phone or computer and receive files directly on the card over your local network. The firmware implements single-file transfers using the [LocalSend v2 protocol](https://github.com/localsend/protocol).

[Download firmware](https://github.com/airhunter/cardputer-localsend/releases/latest/download/LSend-LocalSend.bin) · [Releases](https://github.com/airhunter/cardputer-localsend/releases) · [Report an issue](https://github.com/airhunter/cardputer-localsend/issues)

## Screenshots

| Home | Select a recipient |
|:---:|:---:|
| ![Home screen with the device name, IP address and nearby device count](docs/screenshots/en/home.png) | ![Nearby devices and manual IP entry](docs/screenshots/en/send-to.png) |

| Incoming file | Transfer progress |
|:---:|:---:|
| ![File name, sender and options to accept or reject the transfer](docs/screenshots/en/receive.png) | ![File size, percentage and progress bar](docs/screenshots/en/progress.png) |

Screenshots use the native 240 × 135 resolution and show sample devices and files.

## Installation and setup

These instructions assume that [M5 Launcher](https://github.com/bmorcelli/Launcher) is installed on the Cardputer ADV. You also need a writable microSD card.

1. Download `LSend-LocalSend.bin` from Releases or [build the firmware from source](#building-from-source). Copy the file to the card using a card reader or Launcher's **USB** mode.
2. Safely eject the drive. In Launcher's **SD** menu, select the file and install it.
3. Start the app. On first launch with v0.1.9 or later, press `1` for Simplified Chinese or `2` for English.
4. Select a 2.4 GHz Wi-Fi network. Use `;` and `.` to move up and down, then press `Enter` to select. Press `Tab` to show or hide the password.
5. Open LocalSend on the other device. Make sure both devices are on the same local network and have HTTPS enabled.

The app manages Wi-Fi independently of Launcher. When prompted, press `Y` to save the network or `N` to connect just this once. The app stores one network at a time. Saved passwords are stored in plain text on the device by default.

## Interface language

Press `L` on the home screen to switch between English and Simplified Chinese. The shortcut shows the language you can switch to. It works offline, and the device remembers your choice after a restart.

Switching languages preserves your device name, Wi-Fi settings and certificate. To generate a name in the current language, press `N` on the home screen. Press `R` for another suggestion, `Enter` to save or `Esc` to cancel.

## File transfers

### Receive a file

1. Leave the Cardputer on the home screen. In LocalSend on your phone or computer, select one file and choose the device matching the name and number on the Cardputer. The number is the last part of its IPv4 address.
2. Check the sender, file name and size. Press `Y` to accept or `N` to decline. Requests expire after 45 seconds.
3. The Cardputer saves files in `/LocalSend/` on the microSD card. If a file with the same name already exists, rename the file on the sending device and try again.

### Send a file

1. Press `S` on the home screen and choose a recipient. If the device is missing, select **Enter IP manually** and enter its local IPv4 address.
2. Select a file on the card. A `+` marks a directory. Press `Enter` to open it or `Del` to go up one level.
3. Check the recipient and file details. Press `Y` to send and wait for the recipient to accept.

## Keyboard shortcuts

| Action | Keys |
| --- | --- |
| Refresh nearby devices | Press `R` on the home screen. |
| Manage Wi-Fi | Press `W` to switch networks or forget the saved network. Press `Del` in the list to scan again. |
| Switch languages | Press `L` on the home screen, online or offline. |
| Change the device name | Press `N` on the home screen to preview a new name. |
| Read a long file name | When **Tab More** appears, press `Tab` to page through the full text. |
| Cancel an accepted request | Press `X` while waiting for the sender to start uploading. |
| Switch encryption modes | Press `H` on the home screen. Switching to unencrypted HTTP requires confirmation with `Y`. |

## Compatibility and limitations

- Transfers are limited to one file at a time, under 2 GiB. File names can be up to 180 bytes in UTF-8. Batch transfers, directories, clipboard messages and resumable transfers are unsupported.
- The app supports visible 2.4 GHz Wi-Fi networks with printable ASCII passwords. Discovery and transfers use the default port `53317`.
- HTTPS is enabled by default. PIN verification is unsupported. Use plain HTTP only on trusted networks. Reconnecting to Wi-Fi or restarting the device restores HTTPS.
- The battery percentage and lightning icon are estimates based on voltage. [The Cardputer ADV cannot read charging status directly](https://docs.m5stack.com/en/arduino/m5cardputer/battery).

## Troubleshooting

**No nearby devices appear**

Check that both devices use the same encryption mode and can reach each other on the local network. Guest network isolation and firewall rules can block discovery. Press `R` on the home screen or enter the recipient's IP address manually when sending.

**A received file is missing from Launcher's file list**

Enable **CFG → See All Files** in Launcher, then open **SD → LocalSend**. This setting controls which files Launcher displays.

## Building from source

The project uses Arduino ESP32 and C++23. See [platformio.ini](platformio.ini) for the build configuration. With PlatformIO installed, run the following command from the project root.

```sh
pio run -e m5stack-cardputer
```

The build produces `.pio/build/m5stack-cardputer/firmware.bin`. To keep M5 Launcher, install this file from the microSD card. PlatformIO's **Upload** command can overwrite Launcher's partition table.

## License

Original code is licensed under the [Apache License 2.0](LICENSE). Third-party dependencies retain their respective licenses.

This independent project is not affiliated with LocalSend or M5Stack.
