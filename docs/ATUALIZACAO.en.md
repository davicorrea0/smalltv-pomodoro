# Updating and switching firmware

[Português](ATUALIZACAO.md) · [Español](ATUALIZACAO.es.md)

How the clock updates over the network, what the screen shows meanwhile, and how to use the **SmallTV Loader** to install another firmware without a cable.

> **Status in December 2026.** The "Updating" screen arrives in version 1.28. The SmallTV Loader is in testing ([#277](https://github.com/davicorrea0/smalltv-pomodoro/pull/277)); until it ships in a release, the first install stays as in the [README](../README.md#install). Coming back to Pomo Desk from another firmware joins this guide after the Ultra test.

## 1. Updating over the network

When a new version is out, the panel says so and shows what changed. Tap **Update now**. You can also upload the file by hand in **Settings → Update firmware** (the `.bin` or the `.bin.gz` with the `.sig` from the same release). The stable channel is the default; in **Settings**, *Get test versions* also offers the test versions.

While the file arrives, the clock screen shows:

| Uploading | At the end | If it fails |
|---|---|---|
| ![Updating, bar at 37% and Do not unplug](img/atualizacao/ota-updating-en.png) | ![Restarting with the bar full](img/atualizacao/ota-reiniciando.png) | ![Update failed, Nothing changed and Try again](img/atualizacao/ota-falha.png) |
| "Updating", the bar with the percentage and **Do not unplug**. | "Restarting": the new version opens right after. | "Update failed / Nothing changed" for 10 s; then the clock goes back to its face. The browser shows the reason. |

Simulator screens. The clock uses the language chosen in the panel (Portuguese, English, Spanish, German, Russian or French). The same screen shows up in **recovery mode**.

**Do not unplug the clock** while the screen says "Do not unplug". Before switching, the clock checks the whole file: size, CRC, the complete `.gz` and the project signature. If anything is off, nothing changes and the current version keeps running.

## 2. Switching firmware with the SmallTV Loader

The SmallTV Loader is a small firmware (about 290 KB) whose only job is to receive another firmware. It covers two cases:

- **First install** on clocks whose factory updater refuses the full file (`Not Enough Space`).
- **Switching firmware**, for example to try [smalltv-mod](https://github.com/giovi321/smalltv-mod), another open firmware for the SmallTV.

### Before you start

1. In the Pomo Desk panel, tap **Back up** (under Security). The `smalltv-backup-….json` file keeps settings, focus history, faces, notifications, photos and GIFs. It does not keep passwords or Wi-Fi.
2. Download `smalltv-loader.bin` and the `.bin` of the firmware you will install. Use the plain `.bin`: the loader refuses `.bin.gz`.

Switching firmware may erase the photo storage: that is why the backup comes first.

### Step by step

1. **Upload the loader.** Leaving Pomo Desk, open [recovery mode](../README.md#if-something-goes-wrong) (power it off and on 3 times, under 30 s each), join the `SmallTV-Recuperacao` network, open `http://192.168.4.1`, tap **Update firmware** and upload `smalltv-loader.bin`. Leaving the factory firmware or another firmware, use its own update page.
2. **Join the loader network.** The clock restarts and shows the network and the address. Join the open `SmallTV-Loader` network.
3. **Open `http://192.168.4.1`** and pick the `.bin`. The screen switches to your browser's language.
4. **Upload and wait.** The screen shows "Updating", the bar and "Do not unplug"; at the end, "Restarting", and the new firmware opens.

If the file is refused (another device, a `.bin.gz`, cut short or corrupted), the screen shows the reason and "Nothing changed". The loader stays up: pick the right file and upload again, without unplugging.

![SmallTV Loader screens: start, upload, restart and failure](img/atualizacao/loader-telas.png)

*SmallTV Loader screens from the PC test bench.*

### On a real clock

Photos from the 10 Dec 2026 test of the previous loader version, the same one that is in smalltv-mod ([PR #109](https://github.com/giovi321/smalltv-mod/pull/109)). The flow is the same; this version changes the colours, the tomato and the texts.

| Network and address | The network on the computer | The upload page |
|---|---|---|
| ![The loader showing the SmallTV-Loader network and 192.168.4.1](img/atualizacao/loader-inicio.jpg) | ![The open SmallTV-Loader network in the computer's list](img/atualizacao/loader-wifi.jpg) | ![The clock in front of the upload page at 192.168.4.1](img/atualizacao/loader-pagina.jpg) |

| Uploading | The new firmware running |
|---|---|
| ![Updating, bar at 37% and Do not unplug](img/atualizacao/loader-enviando.jpg) | ![smalltv-mod 3.15.0 panel open after the switch](img/atualizacao/smalltv-mod-painel.jpg) |

**GeekMagic's original firmware:** going back to it has not been tested on a real clock since the 1.24 memory layout. Only try with a 3.3 V USB-TTL adapter at hand for a [serial reflash](RECUPERACAO.md).

## Code

Code, licence and details of the SmallTV Loader in [`loader/`](../loader/).
