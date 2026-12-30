# LocalSend for Cardputer ADV

**English** · [简体中文](README.zh-CN.md)

An unofficial [LocalSend](https://github.com/localsend/localsend) client for the **M5Stack Cardputer ADV**. Transfer files and folders between a microSD card and a phone or computer on the same local network using the [LocalSend v2 protocol](https://github.com/localsend/protocol).

[Download firmware](https://github.com/airhunter/cardputer-localsend/releases/latest/download/LSend-LocalSend.bin) · [Releases](https://github.com/airhunter/cardputer-localsend/releases) · [Report an issue](https://github.com/airhunter/cardputer-localsend/issues)

## Screenshots

| Home | Select a recipient |
|:---:|:---:|
| ![Home screen with the device name, IP address and nearby device count](docs/screenshots/en/home.png) | ![Nearby devices and manual IP entry](docs/screenshots/en/send-to.png) |

| Select files and folders | Transfer progress |
|:---:|:---:|
| ![A folder and two files marked for sending](docs/screenshots/en/select-files.png) | ![Current file progress above overall batch progress](docs/screenshots/en/progress.png) |

| Incoming files | Review the file list |
|:---:|:---:|
| ![Sender, file count, total size and duplicate handling](docs/screenshots/en/receive.png) | ![Four incoming files with relative paths](docs/screenshots/en/manifest.png) |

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

### Receive files and folders

1. Leave the Cardputer on the home screen. In LocalSend on your phone or computer, select files or a folder and choose the device matching the name and number on the Cardputer. The number is the last part of its IPv4 address.
2. Check the sender, file count and total size. For a batch, press `Tab` to review the paths. Press `Y` to accept the entire batch or `N` to decline. Requests expire after 45 seconds.
3. Files are saved under `/LocalSend/` on the microSD card with their original folder structure. If a name is already taken, the new file gets a numbered suffix, such as `Photos/Sunrise (2).jpg`.

### Send files and folders

1. Press `S` on the home screen and choose a recipient. If the device is missing, select **Enter IP manually** and enter its local IPv4 address.
2. Use `;` and `.` to move up and down. With nothing marked, press `Enter` to open a folder marked with `+` or choose a single file. Press `Del` to go up one level.
3. To send a whole folder or several items, press `Space` to mark or unmark each item. You can mix files and folders in the same directory, even across pages. Press `Enter` to review your selection or `Del` to clear it.
4. Check the recipient and file list, then press `Y` to send. If the recipient accepts only part of the batch, only the approved files are sent.

The progress screen stays open between files. The upper bar tracks the current file and the lower bar tracks the batch. The counter at the bottom right shows completed files out of the batch total. A file counts as complete once the Cardputer saves it or the recipient confirms the upload.

Press `X` to stop. Completed files are kept if you cancel or an error occurs. Resend any unfinished files.

## Keyboard shortcuts

| Action | Keys |
| --- | --- |
| Refresh nearby devices | Press `R` on the home screen. |
| Manage Wi-Fi | Press `W` to switch networks or forget the saved network. Press `Del` in the list to scan again. |
| Switch languages | Press `L` on the home screen, online or offline. |
| Check the firmware version | Press `V` on the home screen to see the version and build number. Press `V` again to return to the idle message. The offline screen shows both automatically. |
| Change the device name | Press `N` on the home screen to preview a new name. |
| Read a long file name | When **Tab More** appears, press `Tab` to page through the full text. |
| Cancel a transfer | Press `X` while waiting for an upload or transferring a file. |
| Switch encryption modes | Press `H` on the home screen. Switching to unencrypted HTTP requires confirmation with `Y`. |

## Compatibility and limitations

- There is no fixed file count per batch. Each file must be smaller than 2 GiB. The file list and the upload permissions each have a 4 MiB limit, with up to 8 KiB per JSON entry. If a list is too large, send fewer items at a time.
- Leave space on the microSD card for the transfer list and the file being received. Temporary files in `/LocalSend/.ls-work/` are removed when the transfer ends. If power is interrupted, the app cleans up its leftover files the next time the card is mounted.
- Relative paths may contain up to 8 folder levels and 220 UTF-8 bytes, with at most 180 bytes per name. Empty files are supported. Empty folders, dot-prefixed items and `System Volume Information` are skipped when sending folders. Incoming paths containing hidden items or parent directory references are rejected.
- Clipboard messages and resumable transfers are unsupported.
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

Set the release version with `custom_firmware_version` in [platformio.ini](platformio.ini). Each successful firmware build increments the number in `.build-number`, even if the source files are unchanged. Cleaning the build cache preserves the counter.

Before switching computers, commit and push `.build-number` with your source changes. Clone the repository or pull the latest changes on the other computer before building. The next build continues from the number on that branch. Computers that build independently can use the same number.

## License

Original code is licensed under the [Apache License 2.0](LICENSE). Third-party dependencies retain their respective licenses.

This independent project is not affiliated with LocalSend or M5Stack.
