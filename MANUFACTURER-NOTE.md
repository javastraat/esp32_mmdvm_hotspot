# Commercial Use, Licensing & A Note to Device Manufacturers

**Nice device, not-so-nice story behind it.**

It is disappointing to see my software being used in commercially sold devices without anyone ever taking the time to contact me.

The manufacturer took my software, put it on their hardware and started selling it as part of a commercial product. Yet, apparently, they couldn't even be bothered to host and maintain their own firmware update files. Instead, their devices were pulling firmware updates directly from my original GitHub repository.

This creates a problem for customers: try updating the device, and you may find that it no longer works as expected. My standard firmware is made for an OLED display, so on these devices the screen simply goes dark. Because these are fellow hams, we have since added a separate build for the ST7789 screen (see below), so owners can get their device running.

If your firmware gets corrupted or you need to investigate the alternative firmware developed for this hardware, you can find it here:

https://github.com/fernandofatech/esp32-mmdvm-tft-firmware-fabrica

*(A backup of the seller's factory firmware, shared by a fellow radio amateur to help owners recover their devices. It was not made by us and is not supported by us.)*

The original project and source code can be found here:

https://github.com/javastraat/esp32_mmdvm_hotspot

**A missed opportunity for collaboration**

What makes this particularly unfortunate is that this could have been handled very differently.

Whoever developed and manufactures these devices could simply have contacted me. We could have discussed a commercial licensing agreement, potentially arranged exclusive rights, and worked together to adapt and improve the software specifically for their hardware.

Imagine what we could have achieved by working together. We could have made this one of the greatest DMR hotspot products available.

I created this software because I love DMR, amateur radio and our hobby. This project has always been about contributing something useful to the amateur radio community, not about making money.

**My licensing position remains simple:**

- The original software remains free for licensed amateur radio operators to use.
- Commercial use, redistribution and integration into products for sale require a separate agreement with me, subject to the project license (see [LICENSE](LICENSE)).
- I am open to discussing commercial licensing, cooperation and even exclusive arrangements.
- I want to see this project grow, but I also believe that the people putting their time and effort into developing software deserve recognition and respect.

The TFT build is tested on the LilyGO T-Display-S3, and these commercially sold devices now have their own dedicated build (correct knob, modem and screen pins out of the box, no longer sharing a build with the bare LilyGO) — fully supported, not just an early test. Please let us know if something still doesn't work.

**The door is still open.**

I would genuinely welcome a conversation with the manufacturer. There is still an opportunity to turn this situation into something positive and build a fantastic product together.

73 and keep the spirit of amateur radio alive!

**PD2EMC**

#### Commercially sold devices seen on YouTube

These videos show ESP32 MMDVM hotspots (1.9" LCD / ST7789) that run a modified version of this software and are sold without our permission:

- [New ESP32 MMDVM Hotspot](https://www.youtube.com/watch?v=LwIYA7dw45U) — HamTech M0FXB
- [New ESP32 MMDVM Hotspot](https://www.youtube.com/watch?v=-me04dVFnAc) — HamTech M0FXB
- [ESP32 MMDVM HOPTSPOT](https://www.youtube.com/watch?v=Fb3lHycx_xw) — HamTech M0FXB

*We do not endorse or sell these devices, and we have no connection to the purchase links in the video descriptions. But we made this software for the amateur radio community, so we gladly help fellow hams get their device running: there is an official build for this screen, and it installs from your browser with the [web flasher](https://javastraat.github.io/esp32_mmdvm_hotspot/) (written guide: [FLASH-TFT.md](FLASH-TFT.md)). Black screen? That is the standard (OLED) firmware on a colour-screen device, for example after pressing the "Update" button of the factory firmware. Flashing the TFT build with the web flasher fixes it. Once it runs our TFT build, the Firmware page updates it normally. Did something go wrong and do you want the original firmware back? A full dump of the seller's factory firmware, shared by a fellow radio amateur, is here: <https://github.com/fernandofatech/esp32-mmdvm-tft-firmware-fabrica> (not made or supported by us).*
