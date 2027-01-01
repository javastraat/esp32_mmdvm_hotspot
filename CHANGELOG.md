# Changelog

Notable changes to the ESP32 MMDVM Hotspot firmware. Versions are dated `YYYYMMDD_ESP32` (stable)
or `YYYYMMDD_ESP32_BETA` (beta) - see [`version.txt`](version.txt) / [`version_beta.txt`](version_beta.txt)
for what's actually running, and the Firmware page for an update check.

## 2027-01-01

**Net reminder in the menu of the TFT boards**

- **New in the knob menu: Alerts**, behind System, with the Watch list (it was on the first page) and the new **Net reminder**.
- **Net reminder** shows your nets with the time left until they start. Push one to change it, to switch Screen, Telegram, Pager and DMR text
  on or off, or to remove it.
- **Add a net** works like setting an alarm: it starts with today, the time now and your talkgroup. Choose another talkgroup from your favourites
  or the list, and its name is filled in for you.
- In the **Mode** menu, POCSAG now comes before Off.

**Text messages on your DMR radio**

- **The Watch List and the Net Reminder can send a text to your own DMR radio.** Tick **DMR text**, next to Screen, Telegram and Pager. Your radio
  shows "N0CALL is on TG 91 14:32" as a normal text message. On TFT boards it is in the Watch list menu too.
- **New on the DMR page: Send Text to My Radio**, for a message you type yourself, up to 63 characters.
- The hotspot must be in DMR mode, and your radio must have the DMR ID of Hotspot Config. The text goes out when the radio is quiet, and only
  from your own hotspot: it does not go to the network.
- The test transmission on the DMR page now waits until the modem has sent everything before it stops.

**The LED on the modem**

- **New on the Modem Settings page: Modem LED.** Choose blinking, a short blink every 20 seconds, always on or always off, and click
  **Apply now**. It works at once, without a restart. With the last three, the LEDs of the modes only light up during a call.
- The modem needs firmware 1.6.2 or newer for this. With older firmware the choice is grey.
- The Firmware and Status pages show what newer modem firmware can do on its own line, "Features", and no longer behind the callsigns.

**Modem firmware 1.6.6**

- **New on the Firmware page: modem firmware 1.6.6**, next to 1.6.1. It is for single modems with a 14.7456 MHz
  crystal (MMDVM_HS_Hat). There are no LED versions of it: choose what the LED does with Modem LED. For dual and 12 MHz modems 1.6.1 stays the newest one here, and the page says so.
- 1.6.6 is the work of the MMDVM_HS authors, G4KLX and CA6JAU, with changes by W0CHP (the LED command), MW0MWZ, Ivan Kasatenko
  (the transmit fix), DO2BBC, Jim Ancona, BG4TGO, radongc, Clint Chance and others. Who did what, what we changed and how to build
  it is in `firmware/mmdvm/source/`.

## 2026-12-31

**Backup server for DMR**

- **New on the DMR page: Backup server.** When your server does not answer any more, the hotspot logs in on the second one by itself,
  after about a minute. If that one is silent too, it takes turns until one answers.
- Choose another server of the same network, for example a second BrandMeister server: it uses the same port and password.
- The page and the network screen (TFT boards) show it when the hotspot is on the backup server. It stays there until you save
  the DMR page or restart, or until the backup server fails.
- C4FM > DMR and NXDN > DMR use it too. From the Community Edition by Fernando ([fernandofatech](https://github.com/fernandofatech), PU2TQF).

**Updating the modem**

- **Fixed: "Flash erase failed" on some modem boards.** The hotspot now asks the chip which erase command it knows. Before, it always
  used the newer one, and chips with an older bootloader refuse that. Reported by N2HYO.
- **New: Unlock and update.** Some sellers lock the modem. The Firmware page now says so, and with a click it removes the lock and
  writes the new firmware straight after it. This wipes the old modem firmware, so it asks first.
- **Safer:** the hotspot gets the whole file and checks that it is modem firmware before it touches the modem. A lost connection
  could leave half a firmware before.
- **Fixed: a second try after a failed update** always stopped with "Bootloader sync failed". The page now has a button to restart the
  hotspot too, because the radio stays off after a failed update.

**The blinking LED on the modem**

- **New: modem firmware with a quiet LED,** for a hotspot in a see-through case. Two new choices on the Firmware page: "LED always on"
  (a power light: slow blinking = not started yet, on = OK) and "LED always off". The LEDs of the modes no longer blink in turn
  either, but still light up during a call.
- For single modems with a 14.7456 MHz crystal (MMDVM_HS_Hat). The normal modem firmware has not changed. The page shows which one you have.
- The [full manual](usermanual-full.md) now explains what the LEDs mean.

**WireGuard without a restart**

- **On and off at once,** on the web page and with the knob (Network > Services). Other keys or another server work right after Save too.
- **The status is real now:** "Connected" only when your server has answered. Before, it said so as soon as the tunnel was set up, also
  with a wrong key. The page also says what it is waiting for.
- **A server that does not answer no longer cuts off the hotspot:** the internet traffic goes through the tunnel only after an answer. If
  the server is gone for more than a minute, the hotspot uses the normal internet again and keeps trying, also when the address of
  the server has changed.
- It switches between two calls, or after a minute at most. DMR, DAPNET and MQTT then log in again.

**Web page**

- **Fixed: the messages on the Firmware page** were white on a light box in the dark theme, for example during an online update. They are
  plain text again, with green, red and orange for done, failed and warning.
- **Online update: the page shows the real percentage** of the download now, as the screen of the hotspot does. Before, it was only a
  guess that stopped at 90%.

**ESP32-S3 devkits with Octal memory**

- **New in the web flasher: ESP32-S3 devkit, 16 MB flash, Octal PSRAM,** next to the Quad version, with its own updates. Tested on a
  real board and contributed by [wendells01](https://github.com/wendells01) ([PR #35](https://github.com/javastraat/esp32_mmdvm_hotspot/pull/35)).
- **Which one do you need?** Boards sold as N16R8 can have either type. If yours does not start, or reports "wrong PSRAM line mode",
  install the other one.
- **Did you build the Octal version yourself before?** Save your settings and install the new one over USB once, or the hotspot
  keeps getting the Quad updates.
- **New: ESP32-S3 devkit, 8 MB flash, Octal PSRAM** (usually sold as N8R8), also in the web flasher and with its own updates. Nobody has
  tested an 8 MB devkit yet, so please let us know if you have one.
- **Fixed: the 8 MB devkit refused its own updates,** because it called itself the 16 MB board. Do you have one? Save your settings and
  install the new version over USB once. After that, updates work over Wi-Fi.
- **Fixed: building on Linux** stopped at a file name with the wrong capitals, also by wendells01.

## 2026-12-30

**Watch list**

- **New: a Telegram message when somebody you want to hear comes on the air,** for example "N0CALL is on TG 91". You choose
  callsigns, talkgroups and reflectors (at most 20), and it works in every mode.
- **Click the star next to a call** on the main page to add that callsign, or type one on the new page Messaging > Watch List.
  The page also shows when each one was last heard.
- **On the screen too:** a yellow star on the call screen (TFT boards), at the caller or at the talkgroup, or a notice after the
  call (OLED boards).
- **And on your pager:** a page to your own number after the call, for example "N0CALL TG 91 14:32", while POCSAG is on.
- **With the knob (TFT boards):** the new menu item Watch list shows the last callers. A push puts one on the list (yellow star) or
  takes it off. My list has everything you watch, with Screen, Telegram, Pager and Remove, and you can type a callsign, talkgroup
  or reflector.
- Choose Screen, Telegram and Pager for each entry. Pager is off until you tick it.
- At most one message per entry in 30 minutes, and none for your own calls. For Telegram messages, Telegram must be on.

**Net reminder**

- **New page Messaging > Net Reminder:** a reminder a few minutes before a net starts, for example "Sunday net at 20:00
  on TG 204, in 10 minutes". Choose a day or every day, the time, a talkgroup or reflector and / or a name, and how many
  minutes before. At most 10 nets.
- **Choose Screen, Telegram and Pager for each net.** The screen shows it for 10 seconds, also during a call. Pager is a page to
  your own number, off until you tick it.
- One reminder for each time the net is on, and none in the quiet hours. The hotspot needs the right time for it.

**Band conditions**

- **New page Information > Band Conditions:** how good the HF bands are by day and by night, with the solar flux, the A and K index
  and more. Off until you switch it on. Day or night is highlighted, whichever it is at your location.
- **A new main screen on TFT boards,** after the recent calls, while it is switched on: turn the knob. Settings > Conditions in the menu
  switches it on or off too.
- **A warning** for a magnetic storm or a radio blackout, now or expected, from NOAA.
- The hotspot gets the data every 3 hours, when the radio is quiet. Data: HAMQSL.com, by Paul Herrman, N0NBH.

**Quiet hours**

- **New on the Hotspot Config page: Quiet Hours,** for example from 23:00 to 07:00, every day. The screen is off and calls do
  not wake it; there are no pop-ups, Telegram messages, watch list messages or net reminders. A 112 always
  comes through.
- Turn or push the knob (OLED: press the button) to switch the screen on for a minute. The radio and DAPNET pages go on as
  always. Off until you switch it on; no reboot needed.
- **With the knob (TFT boards):** Settings > Quiet hours, with on / off and both times.
- **A clock in the top bar** of the screen (TFT boards) and the web page shows that quiet hours are switched on: grey, or
  yellow while it is quiet.

**UniversalMesh with the knob (TFT boards)**

- **New in the UniversalMesh menu: Coordinator.** Choose *Automatic* or one of the coordinators nearby, as on the web page. The
  list shows the name, the signal and which one is in use (green). A push applies it at once and it is kept after a restart.

**Call screen with the map (TFT boards)**

- **Easier to read:** the smooth letters of the big text call screen. The callsign is larger, names and places fit better and
  accented letters show as they should (Kraków, São Paulo).

**Main screens of the TFT boards**

- **Today** has the calls, the time on air and the longest call in blocks, and new: the calls per hour. The busiest talkgroups are
  next to it.
- **The network screen** shows the network and the Wi-Fi side by side, the talkgroup you linked, the IP address, only the services
  that are on (green = works, orange = no connection) and how long the hotspot has been on.

**Web page**

- **Fixed: the license link at the bottom** of every page was dark blue on the dark background.
- **The same for the other links,** such as Check now on the Firmware page and the links on the License page.
- **The small grey hints on the pages** (such as Telegram, MQTT, Modem and Network) are easier to read on the dark background.
- **File browsers, Backup/Restore and the database page:** the small grey texts are easier to read in the light theme.
- **Fixed: some buttons had no colour,** such as Upload ZIP on the Backup/Restore page, and the buttons of the Serial Monitor in the
  light theme.
- **Red, green and orange messages** (saved, failed, waiting) are easy to read in both themes, on every page. The messages during a
  firmware update have a colour too.
- **Fixed: System Info never showed its warning colours** for a low battery, little free memory or full settings memory.

**Names and places**

- **Fixed: codes in a name or city,** such as `Eski\u015fehir` instead of Eskişehir, when the caller was looked up online.
- **Letters the screen does not have** now show as the plain letter (Eskisehir, Lodz) instead of being left out or showing as
  odd characters: on the call screen, Recent Calls and the OLED.

**Credits and licenses**

- **Earlier versions had code from MMDVMHost** (Jonathan Naylor, G4KLX, and Ian Wraith) without their full copyright and the GPL.
  That code has been gone since 4 December; [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) now says what it was and whose it is.
- **Modem firmware:** our changes to MMDVM_HS and how to build it are in
  [firmware/mmdvm/source](firmware/mmdvm/source/README.md).
- **WireGuard:** the license file of the original library is added.
- **Third-party parts sorted by name,** in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md), with a table of all parts at the top, and
  on the License page of the hotspot.
- **One license file:** `license.md` and `license.txt` were older copies of [LICENSE](LICENSE) and are gone. The License page now
  shows the full text too, with the part about commercial use of VA3BPF's voice decoder.

**Building it yourself**

- **Fixed: a clean PlatformIO build of the TFT boards failed.** GFX Library for Arduino 1.6.7 is no longer in the PlatformIO
  registry, so it comes from GitHub now (the same version). Reported by Fernando (PU2TQF).

## 2026-12-29

**Pager with the knob (TFT boards)**

- **Mode > POCSAG: on / off:** paging runs next to the voice mode. A push switches it at once, no restart.
- **New menu item Pager,** while POCSAG is on, with its own icon:
  - **Send page:** to your own number, one of the last 5 you used, or one you type. With a ready-made text (Test, QRV,
    Call me, 73) or your own text of up to 80 characters. The screen shows when the page waits for a call to end and
    when it is sent.
  - **Received:** the last 15 pages from DAPNET, the ones to your own number in green.
  - **Sent:** the last 15 pages that went out, and the ones that still wait.
- **Pages you send yourself go first** (Pager menu, web page or API): before the pages from DAPNET or UniversalMesh. When
  the queue (10 pages) is full, the last of those makes room for yours. Before, on a busy talkgroup your page waited
  behind all of them, or was refused.
- **A new time message from DAPNET takes the place of the old one that still waits.** On a busy talkgroup the time messages
  filled the queue, so other pages were dropped, and pagers could get a time that was more than 10 minutes old.
- The queue on the web page now also shows the page that waits for a call to end.

**Services with the knob (TFT boards)**

- **Network > Services:** DAPNET, Telegram, MQTT, WireGuard and UniversalMesh on or off, and at a glance if they work (green =
  works, orange = no connection, grey = off). DAPNET, Telegram and MQTT switch at once; WireGuard and UniversalMesh need a
  restart (push twice).
- **On the page of a service:** its server and login, a **Telegram test message** that says why it failed, forward pages and
  112 to Telegram, publish 112 on MQTT, share DMR and pages over UniversalMesh. Servers, passwords and keys stay on the web page.
- **MQTT without a reboot,** also on the web page: switched on or off, or another broker, login or topic works at once. No
  button on the MQTT page restarts the hotspot any more.
- **Fixed: MQTT lost its connection now and then,** mostly just after a start: several parts of the hotspot sent a message at
  the same time and the messages got mixed up. They go out one by one now, and a slow broker can't hold up a call.
- **More internal memory free:** Telegram (about 12 KB), DAPNET (6 KB), the clock (4 KB) and the mesh discovery (3 KB) run from
  the large extra memory (PSRAM) now. That leaves more room for Wi-Fi and the web page.
- **DAPNET stays logged in when you save something that has nothing to do with its login.** With another server, callsign or
  key it logs in once, also after several saves in a row. Before, each save logged out and in again, and the DAPNET server
  could leave the hotspot waiting for up to 47 seconds.
- **Fixed: a page that waited for a call to end still went out after POCSAG was switched off.** It is dropped now.

**Big text call screen (TFT boards)**

- **The callsign is about 30% larger.** One that is too long for that gets a smaller size, so it never runs into the flag.
- **The name of the talkgroup next to its number during a call** (BrandMeister, when the hotspot has the talkgroup list).
- **During a call the grey line at the bottom is gone,** so the bottom row is easier to read. It is back when the call ends.

**Web page**

- **Modes card on the home page:** POCSAG is right under the active mode now, so you see at a glance what is running. The
  other modes are below the line, under "Switch to".
- **UniversalMesh: Home channel, an encrypted channel of your own.** Fill in the same name, salt and key as on your
  coordinator (UniversalMesh page). Home messages come into the same inbox as Ch 1 and 112, marked **Home**, and **Send
  Home** sends one to your own Wijk, on the web page or with the knob (UniversalMesh menu: a ready-made text or your
  own). It applies at once, no reboot.
- **UniversalMesh: new card "Pop-ups on the screen"** (UniversalMesh page). It has the switches that show a new Ch 1 or
  Home message on the hotspot's screen. The Ch 1 switch was hard to find, below the messages. **Home on screen: on /
  off** is also in the UniversalMesh menu on the TFT, next to the one for Ch 1. A 112 always shows.
- **A blue envelope on the TFT for an unread Home message** (orange = Ch 1, red = 112). The UniversalMesh badge on the
  home page gets the same colours.
- **UniversalMesh: choose the coordinator.** With more than one coordinator nearby you can pick the one to use, on the
  UniversalMesh page (Mesh Status > Use coordinator). It applies at once and is kept across a reboot. *Automatic* is the
  default: the first one that answers.
- **Fixed: with two coordinators nearby the hotspot could switch between them,** so its own coordinator sometimes did not
  hear from it for minutes. It stays with one now.
- **The dot of the coordinator turns orange when it is gone** for about 3 minutes. Before, it stayed green. On *Automatic*
  the hotspot then takes another one that answers.

**From Fernando**

All of this is from Fernando (fernandofatech, PU2TQF), all credit to him (PR #30, and the first one from his
Community Edition):

- **Fixed: the hotspot could restart when the network came up or changed,** sometimes at every start. It happened when a
  name (DNS) was being looked up at that moment. Reported by M7GLB for the Community Edition; this firmware uses the
  same Arduino core.
- **Pager (POCSAG), fixed: long pages were cut off.** A page had to fit in one block, and for some pager numbers (RIC)
  that was only 2 characters. A page now runs on into the next blocks, up to 80 characters.
- **Pager, fixed: extra zeros at the end of numeric pages.** `U`, `*`, `(` and `)` can be sent in a numeric page too.
- **Pager number (RIC): 1 to 2097151.** No pager can have a higher number, so it is refused with a message now. The page
  used your DMR ID as the default; if that is too high, the field is empty.
- **Fixed: a page could go out in the middle of a call.** The check for a quiet radio could be wrong by 1 ms. The same
  kind of time check is corrected in other places too.
- **After a page the modem gets the settings of the active mode back** (levels, hang time, YSF low deviation), not the
  defaults.
- **DAPNET notices a dead connection** after about 2 minutes and logs in again. Before, it could stay "logged in" and
  receive nothing. Reading the message history while a page comes in is safe now.
- **Set up with phone:** while it is on, an unknown address opened over your home network no longer sends you to
  192.168.4.1.
- **Pages with line breaks** or other special characters no longer break the lists on the web page.

## 2026-12-28

- **TFT: a new knob menu, with groups and a wheel of icons.** The menu was one long list. Now large icons turn with the
  knob, with the name and a line that says what each one does. The first page has Talkgroups (or the reflectors of the
  mode), Mode, Radio, Network, Settings and System, and UniversalMesh while it is on; a push opens the group, a hold
  goes one page back. The Mode page (green is the active mode), the UniversalMesh page and the first page of the
  reflector and talkgroup pickers are wheels too; long lists stay lists. Every menu page has a **Back** choice at the
  end. **Everyone gets the wheel after the update.** Rather have a list? **Settings > Menu style > simple**: the same
  groups as a list. "Link TG" (the talkgroup you just heard) is now the first item under Talkgroups. Icons: Open
  Iconic (MIT license).
- **TFT: new icons in the wheel menu.** Mode is a walkie-talkie now (it was a microphone) and Radio is a radio tower.
- **TX level, without a reboot.** The Modem Settings page has a new field **TX level** (RF Settings card): how strongly
  the modem modulates (deviation), 128 is normal. **Apply now** saves it and sends it to the running modem at once, or
  after the current transmission, so you can change it in small steps and listen on your radio. The page says when the
  modem has confirmed it. It was only a hidden setting before. A mode with its own TX level on its page keeps that one,
  and the page says so. New route `/api/tx-level`.
- **TFT: TX level with the knob.** **Radio > TX level** in the menu does the same as the web page: turn changes the level
  in steps of 5, push saves it and sends it to the modem (after the current call), and the screen says when the modem has
  confirmed it. So you can listen on your radio while you change it.
- **TFT: frequency, colour code and RF power with the knob.** New in the **Radio** menu, without a reboot. Frequency:
  push a digit, turn it, then **Apply** twice. Nothing changes before that. It is sent to the modem after the current
  call, and saved when the modem has accepted it; if the modem refuses it, the old frequency stays. The knob only takes
  the amateur band the hotspot is on now, without the satellite parts (435-438 and 145.8-146 MHz, which the MMDVM_HS
  modem firmware refuses too). After a new frequency or colour code the hotspot logs in to the DMR network again, so the
  network has the right values. Mind the rules of the country you are in, and change your radio too.
- **TFT: save a snapshot with the knob.** **System > Snapshots > Save this setup** asks for a name and saves the settings
  in use, like Save to Flash on the web page. A name that exists is only replaced after a second OK. Before, the knob
  could only load snapshots.
- **TFT, fixed: long lists skipped rows.** In a list with more than 200 entries (YSF, D-Star, M17, P25 / NXDN,
  talkgroups) the knob always moved ten rows, so most entries could not be chosen. Now it moves one row at a time, and
  ten only while you spin it fast.
- **TFT: search in the reflector and talkgroup lists.** **Search** on the page of every mode (YSF, D-Star, M17, P25,
  NXDN, DMR and C4FM / NXDN > DMR): type a part of the name, number, place or server with the knob and choose from what
  is found. In DMR it looks in all countries at once, and a number that is not in the list can be linked too, also on
  networks without a list on the hotspot (TGIF, FreeDMR).
- **TFT: add a static talkgroup by search,** or on TGIF by typing its number (Static talkgroups).
- **TFT: delete a snapshot with the knob.** A push on a snapshot now opens a small page with **Load**, **Delete** and
  **Back**. Loading is still two pushes; Delete asks for a second push first.
- **Saving a snapshot to flash is safer** (web page and knob): when the flash is full or the power fails while saving,
  the snapshot that was there stays.
- **Snapshots and export/import now hold the mode settings too:** the active mode and the settings of YSF, D-Star, M17,
  P25, NXDN and the cross modes. So "home" can be DMR and "car" YSF on your reflector. They were never in it, although the
  full manual said so. Snapshots you saved before still load; they leave the modes as they are. Save them again to add
  the mode settings. Older firmware can read a new snapshot and skips the mode settings.
- **Loading a snapshot with the knob keeps your favourites**, of the reflectors and also the DMR ones. Loading it on the
  web page still replaces everything.
- **TFT: screen timeout, time zone and Switch off with the knob.** Settings > **Screen timeout** (never, 1, 5, 10 or 30
  minutes), Settings > **Time zone** (the list of the web page, the clock changes at once) and, on boards with a battery,
  System > **Switch off** (push twice): the modem and the screen go off and the hotspot sleeps until you push the knob.
  Fernando's Community Edition has the screen timeout in its menu too.
- **Fixed: black screen and no modem after an empty battery.** When the battery is empty the hotspot switches itself off.
  After waking it with the button, the screen and the modem could stay off until the power was removed.
- **Pictures of the TFT screens in the manuals.** The full manual (section 13) now shows every screen: start-up, the
  pages, a call, the whole menu and what each item opens. The README and the short manual have a few of them. The
  firmware's own screen code draws them, with made-up callsigns and networks. Three old menu paths in the full manual
  are corrected (Wi-Fi networks, Firmware update, Battery).
- **TFT: page titles are no longer cut off.** Next to the state badge there was only room for about 9 letters, so
  "DMR TG 204" showed as "DMR TG 20". The long titles in the top bar are shorter now (TG 204, RF SETUP, PHONE, MESH),
  and one that still does not fit gets narrower letters. The names in the menu itself are the same as before.
- **TFT, simple menu style:** the hint at the bottom of the Mode page no longer runs through the last mode in the list.
- **New: a Quick Guide.** [quickguide.md](quickguide.md) has the fresh flash, the first start, the knob and buttons, the menu, the top
  bar, "How do I...?" and common problems, with pictures. [quickguide.pdf](quickguide.pdf) is the same on two pages, to
  print or send.
- **Short manual cleaned up.** Several chapters were in it twice, and tables were mixed up. Everything is in it once now,
  and two web addresses that no longer exist are gone.

## 2026-12-27

- **Time zones: Vancouver, Edmonton and Winnipeg corrected.** British Columbia, Alberta and Manitoba no longer change
  their clocks since 2026. The time zone list on the Network page and in the setup wizard now has the right time for
  them. If you live there, **choose your time zone again** on the Network page: the hotspot keeps the old rule until
  you do, and that one is an hour behind in winter.
- **Time zone list: right name after saving.** Argentina and Uruguay showed as Brazil, and Venezuela and Bolivia as
  Brazil Amazon (the time was right). They have the same time, so they now share one entry in the list. The setup
  wizard now also picks the right time zone for browsers in Vietnam and Indiana.

## 2026-12-26

- **UniversalMesh updated** (PD8JO, commit 43b5a50, was a81f0ed; both are called v2.0.0-beta.5). Hotspots and gateways
  with the old and the new version work together. For the hotspot (a mesh node): the list of Wijks shows the right role
  (gateway or repeater) for Wijks heard through another one, if the gateway has the new version too. The rest is for
  gateways: status pages that no longer get lost, a Wijk / Home channel, roaming, and updating sensors over the mesh.
  The hotspot does not take part in that last one: it ignores update commands from the mesh.
- **DMR favourite talkgroups.** A new card on the DMR page keeps up to 16 favourites with a name: **Link** sends a
  short call to the talkgroup from the hotspot (a dynamic link, as if you keyed up on it), and the star in the
  BrandMeister talkgroup list adds or removes one. On TFT boards the DMR talkgroups menu item now opens with
  Favourites, All talkgroups and Add / Remove the linked talkgroup, also for C4FM > DMR and NXDN > DMR, and in DMR it
  is now there on TGIF, FreeDMR and other networks too (favourites only). Each favourite belongs to the network it was
  added on, because TG 91 on BrandMeister is not TG 91 on TGIF; only those of the current network are shown. They are
  part of the configuration export and the snapshots. Nothing is linked by itself. New routes `/api/dmr-favs`,
  `/api/dmr-fav-add`, `/api/dmr-fav-del`, `/api/dmr-link`. The favourites come from Fernando's (fernandofatech,
  PU2TQF) Community Edition fork, all credit to him.
- **TFT: readable pickers.** The reflector and talkgroup screens (DMR, D-Star, M17, P25 / NXDN, YSF, static
  talkgroups) now use the large text of the main menu, with a scrollbar. When a name does not fit in the row, the line
  at the bottom shows it in full.
- **OLED boards: Set up with phone with the button.** The ETH-Elite and the S3 OLED boards have no menu, so they had
  no way to start the setup access point by hand. Now a **5 s hold** of the button does what the TFT menu item does:
  the setup access point (MMDVM-Setup) at once, also while connected, 10 minutes (longer while a phone is on it).
  The OLED shows a Wi-Fi QR code to join it, and then the name, password, `192.168.4.1`, the phones on it and the
  minutes left; a press stops it. A **1-4 s hold** still sends a CW ID; from 1 s on the screen shows what letting go
  does now and counts down to 5 s. The button now also works before there is a network (the OLED waited for one
  first): on the road, with none of the saved networks in reach, the screen says "No network yet" after 15 s with
  the hint, instead of waiting until every network has failed. Button presses also act sooner (the OLED loop no
  longer sleeps a full second).
- **Boards without an SD card: smaller firmware, more RAM.** The DMR user database (SQLite) is now only in the
  ETH-Elite firmware: it needs an SD card, which the TFT and S3 OLED boards do not have. Their firmware is about
  390 KB smaller (the S3 OLED 8 MB goes from 98 % to 86 % of its app slot) and has about 6 KB more internal RAM.
  Callsign lookup over the internet is unchanged. If you added an SD card yourself, the database no longer works.

## 2026-12-25

- **Web Wi-Fi page: Connect now and Save and leave setup.** **Connect now** tries the network in the form at
  once, without a reboot (the same try as the TFT Wi-Fi screen and Improv use), and the page shows the result:
  "Connected to ..., IP ..., saved in slot N", or "Could not connect, nothing was saved". It is saved in the slot
  only when it connects. Over the setup access point, the AP stays on for 2 minutes so the phone sees the result.
  **Save and leave setup** (only while the setup AP is on) saves the slot, closes the AP after 2 s and makes the
  hotspot try its saved networks again from the start, without a reboot: for the phone's own hotspot on the road,
  which is usually off while the phone is on the setup AP. This also works from the usual fallback AP, which before
  stayed up until a reboot once all saved networks had failed. New routes `/api/wifi-connect-now`,
  `/api/wifi-connect-status`, `/api/wifi-leave-setup`.

- **Setup wizard: Wi-Fi step.** Opened over the setup access point (a phone on MMDVM-Setup), the wizard now starts
  with **Your Wi-Fi**: search for networks, pick one (or type its name) and its password. It is saved with the rest
  (the slot that has this network already, else a free one) and joined after the reboot, so a new hotspot no longer
  needs a second round over the AP just for Wi-Fi. The page then says to move the phone to that network and open
  `http://<hostname>.local`. Without a network (and none connected) Save warns once first. A wrong password: the
  setup AP comes back after a minute or two and opens the Wi-Fi page. New route `/api/setup/wifiscan` (no login on
  a new hotspot, like the rest of the wizard); `/api/setup` takes `wifi_ssid` and `wifi_pass`.

- **Setup access point opens the Wi-Fi page**: the captive portal of the fallback AP (all saved networks failed)
  now opens the Wi-Fi page (after the login) on a hotspot that is set up already, as "Set up with phone" does,
  instead of the home page. A new hotspot still gets the setup wizard.

- **TFT: Set up with phone** (menu, after Wi-Fi networks): starts the setup access point (MMDVM-Setup) right
  away, also while the hotspot is connected to Wi-Fi (AP + station), and shows a QR code to join it. The phone
  camera joins it, the captive portal opens the web page: the setup wizard on a new hotspot, or (after the login) the Wi-Fi
  page on one that is set up already, to add the phone's hotspot on the road. Turn the knob for a second code (the page address, for a phone already on it)
  and for "Push = stop now". The screen shows how many phones are on it and the minutes left. It runs 10 minutes,
  and keeps going a minute at a time while a phone is still on it; then the hotspot goes back to normal (AP off and
  the saved networks again, or the AP stays as the usual fallback when none of them work). Before, the setup access
  point only came up after every saved network had failed `wifi_max_retries` times (up to minutes). A connection
  attempt in progress gives way to it, and that does not count as a failed attempt.

## 2026-12-24

- **Web: the caller's state (province, region) on the home page, in the player and in Live View**: the location
  now reads "city, state, country" on the On Air card, in the player and in Live View (current call and recent
  callers), and "city, state" in the City column of **Last 15 Calls**. As on the TFT, filler words at the end of a
  region name (Region, Province, District, ...) are left out, and the state is left out when it is the same as the
  city or the country ("Al Salam, Kuwait", not "Al Salam, Kuwait, Kuwait") or says nothing ("All Regions"). **Last 15 Calls** columns are now
  Time, Dur., BER, Loss, Callsign, Name, City, Country, TG: the talkgroup moved to the end.

- **TFT: big text call screen** (menu **Call screen: map / big text**, saved as NVS key `tft_bigcall`, map by
  default): the live call and the last heard station without the map, in large type that reads from a distance.
  Drawn with u8g2 fonts at their own size instead of the scaled 5x7 font, so the large text has clean edges: the
  callsign in Logisoso 32 px, the caller's flag at 72x54 top right (its own flag set, rendered at that size, so stars,
  crosses and circles stay sharp; the map screen keeps the 24x18 flags), the name in Helvetica bold
  18, then "city, state" and the country in Helvetica 14, the talkgroup bottom left (with the slot only on a duplex
  hotspot: a simplex hotspot is always TS2) and the call's duration bottom right in Helvetica bold 14 ("LAST HEARD
  hh:mm" when it is quiet). Text is cut by its width in pixels, never inside a letter; accented letters of Latin-1
  (Kraków, São Paulo) are drawn. A "city, state" too wide for Helvetica 14 shows in Helvetica 10; filler words at
  the end of a region name (Region, Province, Prefecture, Oblast, ...) are left out, and so is a state that is the
  same as the city or the country, or says nothing ("All Regions", also on the map screen). Same top bar, page dots and footer as the map screen; every mode. The fonts come
  from the U8g2 library (olikraus), added to the TFT builds: its presence switches on the u8g2 font support of
  Arduino_GFX (see THIRD_PARTY_NOTICES.md). The 72x54 flags (`src/display/flags_data_big.h`, made by
  `tools/make_flags.py ... big`) add about 292 KB to the TFT builds.

- **UniversalMesh: Channel 1 chat and 112 emergency messages, with an inbox**: the hotspot now receives the chat
  (Ch 1) and 112 emergency messages of the mesh and keeps the last 20 in an inbox: time, sender, its Wijk (by name
  when known), channel and text. Every message gets a log line. The library already drops repeated and flooding
  112s, and a node never repeats a 112.
  - **Web page** (UniversalMesh page, **Mesh Messages** card, below the settings): the inbox (newest first, 112 in
    red, sent messages in blue, new ones marked, refreshes every 5 s), a **delete button (×) on every message** and
    **Clear messages**. A send box: **Send Ch 1** (to your own Wijk or all Wijks) and **Send 112** (always to every
    Wijk, after a confirmation). The same 112 cannot be sent twice within a minute (the library blocks it).
  - **TFT screen**: a received 112 is a red full screen (blinking border, the message, sender, Wijk and time) over
    everything but updates and reboots, until a push (2 minutes at most); the screen wakes at full brightness and
    goes back to its own brightness afterwards. A Ch 1 message shows as a short notice (8 s) once no call is on.
    An **envelope in the top bar** shows unread messages: orange, red when an unread 112 is among them.
  - **OLED screen**: the same: a 112 shows inverted until the button is pressed (it also switches a display that
    is off on), a Ch 1 message after the call.
  - **Screen menu: UniversalMesh** (only while UniversalMesh is on): **Inbox** (newest first; push reads a message,
    turn goes to older / newer; push on an open message: **Back / Delete / Delete all**, Delete all asks for a
    second push), **Send Ch 1** and **Send 112** (ready-made texts with your callsign, or type one with the
    on-screen keyboard; a confirm screen, for a 112 red and push twice within 5 s, that shows the result),
    **Mesh info** (coordinator, Wijk, packet counters, and the known Wijks with route, signal, distance, clients
    and age) and **Ch 1 on screen: on / off**. With unread messages the item says "UniversalMesh (N new)" and is
    the **first row of the menu**.
  - **Kept across a reboot**: the inbox is saved to `/mesh_inbox.bin` on flash a few seconds after a change, and
    comes back at start-up with its read state (not announced or forwarded again). Messages from before the reboot
    without a clock time say "before the last reboot".
  - **Ch 1 on the screen: on / off** (Mesh Messages card or the UniversalMesh menu, applies at once, NVS key
    `mesh_ch1_ntf`, on by default): off = Ch 1 messages no longer show on the screen, they are still logged and in
    the inbox. A 112 always shows.
- **Home page Services card: UniversalMesh row**: **CONNECTED** once the hotspot is registered in a Wijk, **NOT
  CONNECTED** while it searches for a coordinator, **DISABLED** when UniversalMesh is off. Unread messages show as
  **N NEW** (orange) or **112 NEW** (red, an unread 112 among them), and that row moves to the top of the card.
- **UniversalMesh 112 to Telegram and MQTT**: a received 112 goes to Telegram (when Telegram is on) with the text,
  sender, Wijk, time and the hotspot that received it. Received and sent 112s are published on MQTT topic
  `mmdvm/mesh/112` as JSON (`dir` in / out, `from`, `wijk`, `text`, `time`, `by`). Each has its own switch, on by
  default, applied at once: **Forward 112** on the Telegram page (NVS `tg_112_fwd`) and **Publish 112** on the MQTT
  page (NVS `mqtt_112_fwd`).
- **Fixed: reboots with UniversalMesh on** ("Stack canary watchpoint triggered (espnow_mesh)"): the UniversalMesh
  task got more work (the inbox on flash, the forwarding, the screen notices) and ran out of its 4 KB stack, at
  random moments. It now has 8 KB; measured, it uses about 4.1 KB at most, also after a 112 and a Ch 1 message.
- **Boot Screen Maker** (System Extras; TFT version from fernandofatech's CE fork, all credit to him, OLED version
  added): make your own boot logo in the browser, from your callsign (prefilled, with an optional second line) or a
  picture (fitted or cropped). TFT boards: a 320x170 colour logo with your own text and background colours (the
  bottom strip with the credits and version stays), shown for 3 s right away. OLED boards: a 128x64 black-and-white
  logo (threshold or dithered, optional invert), shown at the next boot. The hotspot checks the file while it
  arrives and only replaces the logo with a complete, valid one. **Default** goes back to the normal boot screen.
  Each logo is also kept in the logo folder under a **name** (follows the callsign or the picture's file name until
  you type one; the same name replaces it), so it stays in the screen menu's **Boot logo** list and the file browser
  after you choose another one. When the flash is nearly full that copy is skipped and the page says why. A colour
  logo set from the LittleFS file browser now also shows at once.
- **Fixed: the TFT boot logo "espmmdvm" did not show** (it was 560 bytes over the 120,000-byte limit, so the
  default boot screen came up): reconverted with one colour bit less per channel, no visible difference.
  `make_tft_logo.py` now does this by itself when a logo would be too large, and stops with an error when it still
  does not fit.

## 2026-12-23

- **Battery saver on TFT boards with a battery** (from fernandofatech's CE fork): on battery (USB unplugged), the
  "Full" brightness shows as "Mid"; Mid and Dim stay as they are, on USB nothing changes. **On by default**, so on
  battery a screen set to Full is a little darker after this update. Menu item **Battery saver: on / off** (only on
  boards with a battery), saved as NVS key `tft_batsave`.

- **Modem found at boot on the commercial 1.9" TFT board, no more NO MODEM at start-up**: after a power-on its
  modem stayed silent for about 20 s, so it missed its version request and its configuration; the screen said NO
  MODEM until the first call, and that call stalled until the modem was set up again. Now the hotspot waits until
  the modem answers before it configures it (12 s at most), and resets it once more when it is still silent 4 s
  after the first reset: it then answers within a second (its wakeup line is also the TFT power line, which
  settles only after the first reset). While the modem has not answered yet and the start-up still tries, the
  screens and the web status page say "STARTING" / "Modem starting..." instead of NO MODEM.

- **DMR page: BrandMeister Manager / TGIF Manager, static talkgroups** (from fernandofatech's CE fork, all credit to
  him): like the BM Manager of Pi-Star / WPSD. With the API key of your BrandMeister account or the token of your
  TGIF device, see the static talkgroups of the hotspot, add and remove them per time slot, and on BrandMeister see
  and drop the dynamic ones. Only shown when the DMR network is BrandMeister or TGIF. HTTPS with the certificate
  checked. The key is stored as binary data: never sent back to the browser, and left out of the configuration
  export, the snapshots and the NVS viewer. On a simplex hotspot (RX = TX) TS0 is offered first: BrandMeister keeps
  the statics of a DMO device on slot 0 (a TS2 static is stored but not used, and SelfCare does not show it).
  Screen menu (knob): **Static talkgroups** in DMR mode once a key is saved: **+ Add from the talkgroup list**
  (BrandMeister: region, then talkgroup, added as static), **+ Make linked TG static**, and push on a static asks
  and removes it (his screen and flow). On a simplex hotspot statics go on TS0.

- **TFT call screen: the map zooms in on callers near you**, like the web Live View (its zoom rules; country box and
  same-country zoom after fernandofatech's CE fork): within ~40° (about 4,400 km) the map shows home, the caller and
  the caller's whole country, drawn from the country outlines the firmware already carries for the Live View
  (Natural Earth 1:110m), with borders and the caller's country lit; a caller from your own country zooms to that
  country. Farther callers keep the world map. The outlines are unpacked once into PSRAM (about 40 KB); the zoomed
  map is drawn only when the caller changes. No extra map data in flash: `worldmap_svg.h` is now one shared copy
  (`inline`) instead of one per file that includes it.

- **Screen menu: Boot logo**: choose the colour start-up logo with the knob. Turning shows each logo of the pack
  full screen with its name; push arms, a second push within 5 s sets it (shown at the next start). First row
  **Default logo** (no colour logo). With no logos on the hotspot, a **Download the logo pack** row downloads it from
  GitHub (~1.6 MB, as System Extras > Bootlogos) with a progress bar.
- **Boot logo pack install checks the free space first** (web page and knob): when the unpacked logos do not fit on
  flash with room to spare, it says how much is needed and writes nothing, instead of filling the flash.

- **Screen menu: Snapshots**: load a configuration snapshot saved on the web page (System Backup > Save to Flash)
  from the knob, for a hotspot that moves between places or networks. Push arms ("Push again: load ..."), a second
  push within 5 s loads it and restarts. From the knob only the radio, network and mode settings are applied;
  Wi-Fi, Ethernet, WireGuard, web login, OTA, MQTT, mDNS, DNS, NTP, the board's pins, the screen and the power
  profile stay as they are. Loading on the web page still applies everything. Flash snapshots only.

- **Screen menu: Calibrate (DMR)** (from fernandofatech's CE fork: idea, layout and flow): finds the modem's RX
  offset by the bit error rate (BER) of your own transmissions, like Pi-Star's MMDVMCal. Key up the radio, the BER
  shows live and each call is added to a list with its offset; turning moves the RX offset 25 Hz (a quick spin
  100 Hz), sent to the modem between calls without a reboot. The TX offset moves by the same amount. Push saves,
  hold or 3 minutes without input cancels (the old offsets come back). While the screen is open, calls from the
  radio are not sent to the network. Only in the menu in DMR mode.

- **Modem ready about 3 s sooner at boot**: the modem serial and the wakeup serial (GPIO 15 on the commercial 1.9"
  TFT board) now start before the modem's reset instead of after it. GPIO 15 floated during the reset, which is
  why the modem stayed silent until a second reset; with both lines steady first, it answers 2.1 s after the first
  reset, after a power-on and after a restart, and is set up 5 s after boot (was 8 s). The second reset stays as a
  fallback.

- **Screen menu (knob / buttons) only offers what applies now** (idea and approach from fernandofatech's CE fork):
  what belongs to the active mode comes first: "YSF reflectors" only while the network is a YSF reflector (YSF,
  DMR > YSF, NXDN > YSF, P25 > YSF), then Mode, "Disconnect talkgroups" only in DMR. Battery only on boards with a
  battery. New items: **Screen off** (backlight off until the next turn or push of the knob; calls do not switch it on), **Restart hotspot** (push
  twice) and **Back** at the end of the list.
- **Screen menu: reflector and talkgroup pickers for every mode, and Link TG** (idea, layout and flow from
  fernandofatech's CE fork), each shown only while its mode is active, at the top of the menu:
  - **D-Star reflectors**: favourites (push links), XLX / DCS and XRF lists with a module picker (turn A-Z, push
    links), add / remove the linked reflector as a favourite, unlink.
  - **M17 reflectors**: the reflector list with a module picker, parrot test, unlink.
  - **P25 / NXDN talkgroups** (also C4FM > P25, C4FM > NXDN and DMR > NXDN): favourites, all talkgroups,
    favourite on / off, unlink.
  - **DMR talkgroups** (DMR on a BrandMeister master) and the **C4FM > DMR / NXDN > DMR talkgroup**: picked from
    the BrandMeister talkgroup list, by country (Worldwide, the countries, Other). In DMR a push links the
    talkgroup with a short key-up (dynamic, as Link TG); not offered on the mesh relay, XLX or TGIF / FreeDMR /
    ADN / SystemX masters, whose talkgroup numbers differ.
  - **Link TG &lt;heard&gt;** (DMR): links the talkgroup of the call on now, or of the last call heard, with one push.
    Not offered when it is linked already.

- **Modem found more reliably at boot** (from fernandofatech's CE fork, issue #63): the five firmware-version tries
  after the modem init never ran (the version starts as "Unknown", the loop only ran while it was empty), so one
  missed answer left the version Unknown. Now all five run. A modem that answered but gave no version is initialised
  again: three times 10 s apart, then every 45 s, six times at most, with the DMR reads held off meanwhile. With no
  modem at all, the first three retries now come after 10 s instead of 45 s.
  Wi-Fi now starts after the modem init (about 5 s, 10 s at most): the current peaks of the Wi-Fi radio
  associating landed on the modem reset and handshake, which on a battery or a weak USB supply made the version read
  fail. The web interface comes up a few seconds later at boot. The UniversalMesh task now waits up to 20 s (was
  10 s) for the Wi-Fi driver, so it cannot give up just as the radio starts.
- **POCSAG: Chinese pager encoding** (from fernandofatech's CE fork, PR #61, asked for by BD4TWO): a new switch on
  the POCSAG page, off by default. For pagers that follow YD/T 1053: text pages go out as GB2312 with SI/SO shift
  codes (ASCII runs get 0x0F, Chinese runs 0x0E and each character as GB2312 with the high bits removed; characters
  GB2312 lacks become `?`). Applied just before the page goes on air, so DAPNET, the ESP-NOW relay, the test
  message and `/api/send-pocsag` all get it, while the queue, MQTT, Telegram and the web history keep the readable
  text. Leave it off for other pagers: they would show garbage. Saved as NVS key `pocsag_cn`; the GB2312 table
  (7445 characters, `tools/make_gb2312_table.py`) adds about 29 KB of flash. Host test `test/test_yd1053.cpp` checks
  the two messages BD4TWO confirmed on his pager.

## 2026-12-19

- **UniversalMesh v2.0.0-beta.5** (PD8JO, commit a81f0ed, was beta.3): same packet format as beta.3, so beta.3
  and beta.5 hotspots and gateways work together. For the hotspot (a mesh node): the duplicate filter now includes
  the sender's boot counter, so a node that restarted is no longer ignored for a while; 112 emergency messages are
  not repeated by nodes and are flood-protected. New for gateways (not the hotspot): ESP-NOW cluster mode between
  gateways close together, the D1L / Solar P1 support and status pages, and a LoRa gateway without MQTT now runs as
  WTW repeater, unless "Standalone Coordinator (No MQTT)" is ticked: a repeater does not take the hotspot as a
  client, so the hotspot finds no coordinator there (the DMR relay over the mesh still works, it broadcasts).
- **Setup wizard asks for your radio and where you want to talk**, and that picks the active mode, cross modes
  included: DMR, Yaesu C4FM, NXDN, P25, D-Star or M17 radio, on DMR talkgroups or a YSF, NXDN, P25, D-Star or M17
  reflector (a Yaesu on DMR talkgroups = C4FM > DMR, a P25 radio on a YSF reflector = P25 > YSF). Pairs that would
  need a vocoder are greyed out; the page says how to set the radio (DN or VW for a Yaesu). The BrandMeister server and
  password are only asked (and changed) for DMR talkgroups; the colour code, RAN or NAC follows the radio. After the
  reboot a reflector mode opens its own page to pick a reflector. Before, setup always made DMR on BrandMeister active.
- **Home page Modes card grouped by radio**: the active mode with its state on top, the other modes as small buttons
  grouped by the radio they are for (DMR, Yaesu C4FM, NXDN, P25, D-Star / M17), one click (and a confirm) switches.
  The Active mode list has the same groups. Before, every mode had its own row with a DISABLED badge.
- **Two more cross modes: C4FM > P25 and P25 > YSF** (menu Cross Modes), both ways, without a vocoder: C4FM VW
  (voice wide, full rate) and P25 carry the same IMBE voice, the hotspot only re-packs it. ⚠️ Not yet tested on the air.
  - **C4FM > P25** (like G4KLX's YSF2P25): a Yaesu in VW on a P25 reflector (the P25 page's), with your DMR ID and
    the P25 page's NAC. Reflector calls come back to the Yaesu in VW with the caller's callsign; encrypted calls are
    not sent. A radio in DN / V/D mode 1 is shown but not sent ("set the radio to VW"). The modem runs YSF with the
    YSF page's settings.
  - **P25 > YSF**: a P25 radio on a YSF reflector or FCS room (the YSF page's), in VW with your callsign (DMR ID
    lookup of the radio's ID, the hotspot's callsign until it is known); encrypted calls are not sent. The reflector
    comes back on the P25 talkgroup the radio called last (TG 1 until then), from the caller's DMR ID (else yours).
    Only VW callers can be heard; DN callers are counted and named on the page.
  - New `ysfp25_codec`: VW frames as a Yaesu sends them, P25 header / LDU1 / LDU2 / terminator, an IMBE FIFO between
    the two rates, on fernandofatech's P25 code. Host test with the 65 test overs: bit exact both ways (28496 voice
    frames), the VW calls rebuilt byte for byte, and the LDUs equal what the P25 mode builds itself.
  - The P25 mode got the same bridge hooks as NXDN and YSF (nothing changes while P25 runs on its own). Pages
    `/mode-ysf2p25`, `/mode-p252ysf`, mode bar, dashboard, TFT mode list, web player. The menu has a P25 group now.

- **Two new cross modes: C4FM > NXDN and NXDN > YSF** (menu Cross Modes), both ways, without a vocoder: C4FM DN and
  NXDN carry the same AMBE+2 voice, the hotspot only re-packs it. ⚠️ Not yet tested on the air.
  - **C4FM > NXDN** (like G4KLX's YSF2NXDN): a Yaesu in DN on an NXDN reflector (the NXDN page's), with your NXDN ID
    (the same setting as DMR > NXDN). Reflector calls come back to the Yaesu with the caller's callsign. A radio in
    VW / V/D mode 1 is shown but not sent ("set the radio to DN"). The modem runs YSF with the YSF page's settings.
  - **NXDN > YSF**: an NXDN radio on a YSF reflector or FCS room (the YSF page's), with your callsign (radioid.net
    lookup of the radio's NXDN ID, the hotspot's callsign until it is known). The reflector comes back on the NXDN
    group the radio called last (TG 1 until then); a YSF caller shows on the radio as 65519 (or their DMR ID when it
    fits in 16 bits). Only DN callers can be heard; VW / FR are counted and named on the page.
  - New streams `Ysf2NxdnUp` / `Nxdn2YsfDown` on fernandofatech's AMBE+2 FIFO (no DMR step in between). Host test
    with the 65 test overs: bit exact both ways (28730 / 28716 speech frames), late entry finds the caller.
  - Everything in the mode core task: the network side is the NXDN or YSF mode's own, as for DMR > NXDN / DMR > YSF.
    The buffers go in PSRAM at the first start. Pages `/mode-ysf2nxdn`, `/mode-nxdn2ysf`, mode bar, dashboard,
    TFT mode list, web player.
  - The Cross Modes menu is now grouped by the radio: C4FM, NXDN, DMR.

## 2026-12-18

- **Listen in VLC: `tools/hotspot-listen`**: a small Node.js script (Node 18+, nothing to install) that does what
  the web player does on a computer: it polls the hotspot, decodes with the same `voice.js`, and serves the sound as
  a WAV stream on `http://localhost:8000/` for VLC (Media > Open Network Stream) or any other player, or writes it
  to stdout (`--stdout | vlc -`). Silence between calls keeps the stream running. `--lan` lets other devices on the
  network listen too (a phone with VLC). Logs in with `--user` / `--pass` (this logs the browser out, the hotspot
  has one login) or uses the browser's session cookie (`--cookie`). The AMBE+2 decoder (DMR, YSF DN, NXDN) is
  VA3BPF's: amateur radio use only.
  - The caller goes along as the stream's title (ICY metadata, like internet radio): VLC shows "DL4FCT - Jens · TG 91
    · DMR · ON AIR" as Now Playing. The terminal prints each new caller too.
- **Web player: Custom sound and a waterfall**:
  - **Sound → Custom**: four vertical sliders (up = louder, like a graphic equalizer) of ±12 dB: Low (300 Hz), Mid (1 kHz), Presence (2 kHz), High (3.2 kHz). Not more:
    the voice stops at 4 kHz. Remembered in the browser; the presets leave the four at 0 dB.
  - A strip under the caller shows what you hear as a **waterfall** (0-4 kHz, like an SDR) or as **bars**; click it to
    switch, or turn it off. The browser's own sound analyser, nothing extra on the hotspot.
- **Web player: sound presets, and the caller on the lock screen**:
  - **Sound** next to Auto volume: *Flat* (as before), *Radio voice* (300-3000 Hz: less hum and less of the
    codecs' hiss) or *Clear* (a little more presence around 2 kHz, good with earbuds). Remembered in the browser.
  - The caller shows as "now playing": callsign and name, talkgroup or reflector with ON AIR / last heard, on the
    phone's lock screen and notification area, on a Bluetooth headset or car display, and in the computer's media
    controls. Browsers only show that while a real media file plays, so a hidden audio element loops 6 s of silence
    (made in the page) while the player plays; the sound itself still goes straight to the speakers. On Android that
    may also keep it playing with the screen off.
  - The media buttons (play / pause, headset button) start and stop listening; in M17, linked to a reflector, they
    stay the talk button's PTT.
- **Web player: no false "decoder not updated" with an older voice.js**: since the talk button, a `voice.js`
  without the Codec 2 encoder (voice-3, e.g. still in jsDelivr's cache for some hours after a release) counted as
  old, and the player said "no sound: the voice decoder is not updated yet" during DMR calls, although that file
  plays every mode. Listening now only needs the decoders; only the talk button needs the encoder and says so. The
  player still looks for the newest copy first and only hands a complete one over to the hotspot.
- **Web player: DMR no longer choppy when network packets are lost**: the radio got a silence frame for every lost
  voice packet, the player did not, so a lost packet was a skip (60 ms of speech gone, the next word too early). At a
  few % loss (seen from the mesh) that sounded choppy. The player now gets the same silence frames as the radio.
- **Web player: talk on M17 from the browser (Hold to talk)**: in M17 mode, linked to a reflector, the player shows
  **Hold to talk** (or the space bar). The browser records the microphone, resamples it to 8 kHz and encodes Codec 2
  3200 with the same `voice.js`; `POST /api/m17-talk` hands the frames to the hotspot every 120 ms, and the M17 task
  sends them to the reflector as your own call, every 40 ms (network only, nothing on RF). A radio or network call
  goes first (busy); a 320 ms cushion, a late post holds the stream instead of putting silence inside words, 1.5 s
  without posts or 3 minutes ends it. **Tap to start, tap to stop**, and the headset's play/pause button as PTT while
  the player plays: a phone with a Bluetooth headset becomes an M17 handheld. The microphone needs an https page:
  an https reverse proxy, or the hotspot's address allowed in Chrome (see the manual). `voice.js` now exports the
  Codec 2 encoder (`voice-4`, rebuilt, identical to the CE build); its 800 byte frame buffer is in PSRAM, made at the
  first press. From fernandofatech's (PU2TQF) CE fork (83e7eb8, CE PR #56), including his tip to draw the TFT call
  screen once before the first frame.
- **DMR > YSF / DMR > NXDN: the DMR session is closed when you switch**: going from a logged in DMR to one of
  these cross modes now sends RPTCL, as every other mode switch already did, so the master drops the old
  session at once instead of after its timeout (and stops sending talkgroup traffic to the hotspot meanwhile).
  From fernandofatech's (PU2TQF) CE fork.
- **Live View: the Hoseline link is gone**: the 🔊 button in the top bar plays the current call in the
  browser in every mode (DMR included, also from the mesh), so the "Listen to TG n on Hoseline" link under
  the caller was not needed anymore. `/api/dmr-activity` no longer sends the `bm` field it used.
- **Web pages hung, with the mesh on**: the web server's routes (now about 300) each leave a few small
  objects on the heap. All were under the 128-byte PSRAM threshold, so together they took about 44 KB of
  internal RAM. With the UniversalMesh on, the Wi-Fi driver then had nothing left (internal RAM at 6-8 KB,
  failed Wi-Fi buffers many times a second): pages loaded slowly or not at all, and lists waited for "low
  memory". On boards with PSRAM the routes now go to PSRAM: on the test board internal RAM stays at 48 KB
  (lowest 37 KB) with the mesh on, with no failed allocations.
- **Lists no longer wait forever on a busy frequency**: a list download waits for the radio to be quiet for
  5 s. With a talkgroup relayed nearly nonstop that never happened, and the NXDN page stayed at "Loading the
  reflector list...". Now, on boards with PSRAM, a list that waited 60 s for a quiet radio downloads anyway
  during a call (memory is still checked; the log says so once). Without PSRAM it keeps waiting as before. The
  NXDN, P25 and DMR > NXDN pages show why the list waits and when it downloads anyway, e.g. "waiting: radio
  busy (call on the air) (23 s), downloads anyway in 37 s".
- **DMR > NXDN, the fourth cross mode**: your DMR radio on an NXDN reflector, both ways. Page
  *Cross Modes > DMR > NXDN* (`/mode-dmr2nxdn`): the mode bar, state and counters, the NXDN reflector (the
  NXDN page's list with search and favourites, or a host by hand), the talkgroup the radio hears the reflector
  on, and your NXDN ID. You call any talkgroup on TS2: the call goes to the reflector with your NXDN ID (NXDN
  IDs have 16 bits: set yours from radioid.net; the default is your DMR ID when it fits, else 65519). The
  reflector comes back on the talkgroup you called last (TG 9 until then); an NXDN caller shows with their DMR
  ID when radioid.net knows the callsign, else with the hotspot's ID; the hotspot's screen shows the callsign.
  No DMR network login while it runs. The modem and radio side stay with the DMR task, the NXDN network side
  is the NXDN mode's own. Built like DMR > YSF, on the NXDN > DMR streams (fernandofatech's AMBE+2 code and
  NXDN port). Takes no internal RAM while it is off. Also on the dashboard, the TFT mode screen and the web
  player. Not yet tested on the air.
- **NXDN > DMR, the third cross mode**: an NXDN radio on a DMR talkgroup, both ways, through the DMR network
  login the hotspot already has. Page *Cross Modes > NXDN > DMR* (`/mode-nxdn2dmr`): the mode bar, the DMR
  talkgroup (a number or the BrandMeister list with **Use**), state and counters. You talk on any NXDN group:
  the call goes to the DMR talkgroup with your DMR ID. DMR calls on the talkgroup come back to the radio on the
  NXDN group it called last; NXDN IDs have 16 bits, so a DMR caller above 65519 shows on the radio as 65519 (the
  hotspot's screen shows the DMR caller). RAN, TX level and hang time are the NXDN page's. No vocoder: NXDN and
  DMR carry the same AMBE+2 voice, only the DMR error correction is redone. Built like **fernandofatech's**
  C4FM > DMR, on his AMBE+2 streams (`ysf2dmr_codec`) and his NXDN code; the 65 test overs go through both
  directions bit exact. Also on the dashboard, the TFT mode screen and the web player. Not yet tested on the air.
- **C4FM > DMR and NXDN > DMR pages: a warning in UniversalMesh mode**: both need a direct DMR network login.
  With DMR from the mesh the pages say so while the mode is still off (before, only after making it active).
- **NXDN > DMR takes no internal RAM while it is off**: its buffers and queues live in PSRAM and are made when
  the mode starts. With them at boot, Wi-Fi on the ETH-Elite in UniversalMesh mode connected but passed no traffic.
- **README: a cross mode matrix**: radio, network, what is heard, host tests, and that none of the three cross modes
  has been tested on the air yet.
- **Cross mode pages: the lists of the single mode pages**: DMR > YSF has the reflector list as on the YSF page
  (whole list, country, favourites, a host by hand); C4FM > DMR has the BrandMeister talkgroup list of the DMR
  page (search, region, names) with a **Use** button. C4FM > DMR says *Standby* for the DMR network while the
  mode is off (it said "Not connected"). README, both manuals and `API.md` describe the cross modes.
- **DMR > YSF, the second cross mode**: your DMR radio on a YSF reflector (or FCS room), both ways. Page
  *Cross Modes > DMR > YSF* (`/mode-dmr2ysf`): the mode bar, state and counters, a reflector search (the same
  reflector as the YSF page) and the talkgroup the radio hears the reflector on. You call any talkgroup on TS2:
  the call goes to the reflector with your callsign; the reflector comes back on the talkgroup you called last
  (TG 9 until then). A YSF caller shows on the radio with their DMR ID when radioid.net knows the callsign
  (from their second call), else with the hotspot's ID; the Talker Alias shows the callsign and name. Only DN
  callers can be heard: VW / FR needs a vocoder (counted, and the page says so). No DMR network login while it
  runs. Also on the dashboard and the TFT mode screen; the web player hears both directions. The modem and
  radio side stay with the DMR task; the YSF network side is the YSF mode's own. The AMBE+2 conversion is
  **fernandofatech's** (`ysf2dmr_codec`, the streams of his C4FM > DMR); his 65 test overs go through both
  directions bit exact.
- **Web player: the cross modes play**: during C4FM > DMR calls the player said "no sound for YSF2DMR yet";
  both cross modes carry AMBE+2 and now play like DMR.
- **C4FM > DMR, a new mode in the new Cross Modes menu**: a Yaesu C4FM radio in DN talks on a DMR talkgroup, both ways,
  through the DMR network login the hotspot already has. Your call goes to the talkgroup with your DMR ID;
  DMR calls on that talkgroup come back to the radio with the caller's callsign. No vocoder: DN and DMR carry
  the same AMBE+2 voice, only the error correction is re-packed (VW / FR and V/D mode 1 are refused with
  "set the radio to DN"). Page *Cross Modes > C4FM > DMR* (`/mode-ysf2dmr`): the mode bar, the talkgroup, state
  and counters. Also on the dashboard and the TFT mode screen. While it runs, the DMR task keeps its login
  and only leaves the modem; switching between DMR and C4FM > DMR keeps the login. The web player hears both
  directions. The cross mode (`mmdvm_ysf2dmr`, the streams in `ysf2dmr_codec`, `dmrBuildVoiceBurstWith`, the
  network-only DMR state and the page) is **fernandofatech's**, from his Community Edition fork (5637ebf, with
  his fixes up to 9414ad6); his 120 host checks pass on our copy. New here: the hotspot links the talkgroup
  with a short call (`dmrRequestLinkTg`), and the page uses our mode bar.
- **UniversalMesh page: on/off, status, forward**: the first card is now the UniversalMesh on/off switch (it was
  called "Forward BrandMeister to the mesh", but on its own it forwarded nothing: it puts the hotspot in the mesh).
  It shows on and locked while DMR or POCSAG takes its traffic from the mesh. The third card, *Forward to the
  mesh*, has DMR and POCSAG (one at a time, as before) and the other voice modes greyed out as "not yet",
  plus the DMR hops; all greyed out while UniversalMesh is off. Same settings as before, nothing to redo.
- **Credits checked in every file**: Fernando (fernandofatech) is now named in the headers of the files that
  came from him but did not say so: the YSF code he wrote (`ysf_codec`, `system_ysfdir`, `web_handlers_modes.h`,
  PR #12), `html_out.h`, and the D-Star mode ported from his Community Edition (`dstar_codec`, `mmdvm_dstar`,
  `system_dstardir`, `web_handlers_dstar`, `mode_dstar.h`). Our own files without a copyright line got one.
  The player credits (manuals, README, License page, `THIRD_PARTY_NOTICES.md`) now say VA3BPF's decoder plays
  DMR, YSF DN and NXDN, and name Fernando's conversion code.
- **Web player: NXDN too**: NXDN carries AMBE+2 as well, in the same 72-bit frame layout as DMR. The hotspot
  takes the voice out of every NXDN frame (from the reflector and from the radio) and hands it to the
  player in that layout, so VA3BPF's decoder plays it; no new `voice.js`. Calls whose VCALL header says
  encrypted (cipher type) are left out. The NXDN frame code used for it (`nxdn_codec`, including the
  AMBE+2 re-coding) is **fernandofatech's**, from his Community Edition fork.
- **Test QSO for NXDN**: `test-audio/nxdn`, the podcast QSO as NXDN calls on TG 10 (made-up IDs 65001 and
  65002), from the same AMBE+2 frames as the DMR test; `qso_reflector.py nxdn` plays them as an
  NXDNReflector (UDP 41400). Builder: `tools/test-reflector/make_nxdn_voice.cpp`.

- **Web player: YSF normal mode (DN) too**: DN carries the same AMBE+2 voice as DMR, only with other error
  correction around it. The hotspot takes the 5 voice frames out of each DN frame and re-packs them as DMR
  frames, so the player's DMR decoder (VA3BPF's) plays them; no new `voice.js`. The conversion is
  **fernandofatech's** (`src/mmdvm/ysf2dmr_codec.*`, from his Community Edition fork, where it drives his
  C4FM > DMR cross mode), copied with thanks: only the voice conversion, not his bridge. His host tests
  (golden values from YSF2DMR) pass on the copy.
- **Test QSO for DMR and YSF DN**: `test-audio/dmr` (DMR group calls on TG 9) and `test-audio/ysf-dn` (DN
  calls), the podcast QSO coded as AMBE+2 with VA3BPF's encoder. `qso_reflector.py dmr` is a small Homebrew
  master (UDP 62031) for the DMR files; the DN files go through `qso_reflector.py ysf` like the VW ones.
  Builders: `tools/test-reflector/make_dmr_voice.cpp`, `make_ysf_dn.cpp`.
- **Web player: an outdated voice decoder is replaced by itself**: when the copy on the hotspot lacks a
  decoder, the player loads the complete one from GitHub (with the decoder version in the link, so the
  browser can't keep an old cached copy) and replaces the hotspot's copy.

- **Web player: DMR too**: the player now also plays DMR calls, from the network (BrandMeister, TGIF,
  XLX, ...) and from the radio, on both time slots (one call at a time: the first slot with voice, until it
  has been quiet for a second). Encrypted calls (privacy bit in the call's header) are left out. The
  decoder is **dmr-vocoder by Junqiang Shi, VA3BPF / BG8AM**: his own AMBE+2-compatible vocoder, written
  for OpenDMR (open firmware for the Baofeng DM-32UV). We are very thankful that he lets us use it: he
  gave his written permission for amateur radio in https://github.com/va3bpf/OpenDMR/issues/572. Selling
  hardware with this firmware on it needs his separate written permission for his part (our own
  commercial consent does not cover it), and his licence grants no patent rights (AMBE+2 is DVSI's
  technology): see `LICENSE`, `THIRD_PARTY_NOTICES.md` and the License page. It is in the same
  `voice.js` (now 201 KB gzipped, 28 KB more, with his full licence inside the file); hotspots fetch the new file by themselves (decoder version
  "voice-3"). Checked: the decoder in the browser gives the same samples as on the PC, and speech coded
  into DMR voice bursts and taken out again the way the hotspot does comes back with the same loudness
  over time as the original (correlation 0.975).

## 2026-12-15

- **TFT Wi-Fi screen: picking a saved network without Wi-Fi rebooted the hotspot**: a tester's
  hotspot had no Wi-Fi ("DMR connecting", setup network MMDVM-Setup running); choosing a saved
  network in the menu restarted it. Two things went wrong together. The screen's network search
  and the connect to the chosen network used the Wi-Fi driver at the same time from two tasks
  (the search could even disconnect in the middle of the connect). Now a chosen network goes
  first: the connect waits for a running search to end, and a search asked for during the connect
  starts after it. And when the switch came from the setup network, it was closed with mDNS still
  running on it; it is now closed the same way as when a typed network connects (mDNS stopped,
  then started again for the home network).
- **Live View: "Listen on Hoseline" link**: when the hotspot is on BrandMeister and a DMR talkgroup
  is active, Live View shows a link that opens the BrandMeister Hoseline for that talkgroup, so you
  can listen in the browser. Only for talkgroups above 90 (Hoseline refuses the lower ones). A
  UniversalMesh node gets the DMR traffic over the mesh, not from BrandMeister itself, so the sending
  hotspot now tells the mesh which DMR network it uses (`[MESH] DMR network of the sender: ...`); the
  link then shows on the mesh nodes too. Hoseline is a service of the BrandMeister network.
- **Web player: listen to M17 calls in the browser**: a round 🔊 button in the top bar, next to the
  theme button, opens the player in its own small window. It plays the M17 calls the hotspot hears,
  from the radio and from the reflector, with the Codec 2 voice decoder running in the browser (both
  M17 voice types, 3200 and 1600). The page asks the hotspot for new voice frames 4 times a second, no
  extra server needed. The hotspot only keeps voice frames while a player is open; the buffer (4 KB
  PSRAM) is made the first time a player asks. "Auto volume" (on by default) brings quiet and loud
  stations to the same level. Built so other modes can be added later. Same idea as the M17 Project's
  M17Web.
- **Web player decoder kept on the hotspot**: the voice decoder (156 KB) is stored in LittleFS
  (`/player`), so the browser doesn't need the internet for it. A hotspot that doesn't have it gets it
  two ways: the player hands over its own copy at Play, or the hotspot downloads it from GitHub when
  the radio is quiet (Server Lists page, "Web player decoder"). The hand-over matters on a busy
  talkgroup, where the radio is never 5 s quiet for a download. Delete `/player` and it comes back the
  next time someone presses Play. Without room in LittleFS the player loads the decoder from GitHub.
- **Credits for the web player**: Codec 2 by David Rowe and contributors (LGPL-2.1), Kiss FFT by Mark
  Borgerding (BSD-3-Clause) and Emscripten, which compiles them for the browser, are credited in
  `THIRD_PARTY_NOTICES.md`, on the License page and in the README, with their licences next to the
  decoder in `tools/codec2-wasm/dist`. BrandMeister Hoseline and M17Web are thanked for the ideas.
- **Theme button no longer replaces the player icon**: switching the theme turned the 🔊 button into
  a second sun.
- **Login page shows which hotspot it is**: the heading and the browser tab show the callsign and
  the Location from the Hotspot page ("PD2EMC - Mobile"), so with more hotspots you can see which one
  you're logging in to. No Location when it's empty.
- **Web player: P25 too**: the player now also plays P25 calls (IMBE voice), from a reflector and from
  the radio, with the caller and the talkgroup on its card. Encrypted calls stay silent: the first
  quarter of a second of every call waits until the hotspot knows whether it is encrypted, so not even
  a burst of noise comes through. The decoder is RadioFoundry's IMBE decoder (MIT, with parts from
  mbelib, ISC), all credit to The RadioFoundry Authors. The hotspot keeps up to 10 s of voice for the
  player in PSRAM (20 KB, only while a player is open), 5 s on boards without PSRAM.
- **One decoder file for the player**: the Codec 2 decoder (M17) and the IMBE decoder (P25) are now one
  file, `voice.js` (168 KB gzipped, only 9 KB more than Codec 2 alone), stored in LittleFS as
  `/player/voice.js.gz`. A hotspot with the old Codec 2 copy removes it and gets `voice.js` the same
  ways as before (handed over by the player, or from GitHub when the radio is quiet). The old
  `tools/codec2-wasm` file stays on GitHub for hotspots with the 2026-12-15 firmware. Credits on the
  License page and in `THIRD_PARTY_NOTICES.md`, licences next to the file in `tools/voice-wasm/dist`.
- **P25 and NXDN: calls from a reflector no longer cut into pieces**: the network watchdog ("3 s
  without a packet") compared the time from before reading the packets with the time stored while
  reading them, which made it go off after almost every packet. A call from the reflector became a row
  of short calls, with an end-of-call to the radio in between. The watchdog now runs before the packets
  are read, as in the other modes. The same bug is in the Community Edition.
- **All modes: calls from the radio no longer cut off by mistake**: the same timing mistake in the
  part that feeds the modes their modem frames could end a call from the radio ("no EOT", "no
  terminator") whenever reading the modem took into the next millisecond. The modes now get the time
  after the modem was read.
- **Web player: D-Star too**: the player now also plays D-Star calls, from a reflector and from the
  radio. The decoder is RadioFoundry's 2400 bit/s MBE decoder (MIT, codebooks from mbelib, ISC), all
  credit to The RadioFoundry Authors; it is in the same `voice.js` (now 173 KB gzipped, 5 KB more).
  Hotspots fetch the new file by themselves (decoder version "voice-2"). D-Star radios use DVSI's
  chip; this is an open decoder for the same voice frames.
- **D-Star: link to a reflector that is not in the list**: the D-Star page has an **Own host** field
  next to **Link to**, for your own XLX or a test reflector. The name decides the protocol (XRF =
  DExtra, DCS / XLX = DCS, standard ports). The host is saved with the reflector, so the hotspot links
  it again after a restart; linking a reflector from the list or Unlink takes it away. Also in the API:
  `/api/dstar-link` with `host`.
- **Manual and README up to date for all voice modes**: the manual still said D-Star, P25 and NXDN
  were "not implemented yet". It now has sections for the D-Star, P25 / NXDN and M17 pages (with
  credit to Fernando's Community Edition), the TFT **Mode** menu lists all modes, and the README lists
  the web player and its page.
- **Test audio**: a podcast QSO of PD2EMC and PD8JO, cut into its overs for M17, P25, D-Star and YSF
  (`test-audio/`), and a small test reflector (`tools/test-reflector/qso_reflector.py`) that plays it to
  a hotspot, so you can hear the web player, or your radio, without anyone on the air. It keeps up
  when the hotspot restarts during a QSO, and for YSF it can record what your own radio sends.
- **Web player: YSF wide mode (VW) too**: YSF calls in wide mode (VW, "voice full rate") carry IMBE,
  the same voice as P25, so the player plays them with the decoder it already has (no new file). The
  hotspot takes the five IMBE frames out of every YSF frame, from the reflector and from the radio.
  Heard with a real Yaesu both ways. YSF in its normal DN mode uses AMBE+2 (like DMR and NXDN) and has
  no sound yet: the player says so during such a call. The YSF test QSO is built the way a Yaesu sends
  VW (copied from a real call: a radio ignored frames built differently).

## 2026-12-14

- **Live View: country borders visible again**: the border lines were 0.15 screen pixel wide and quite
  transparent, so the map looked like one landmass. Now 0.7 pixel and a bit stronger, in the dark and
  the light theme; they stay thin when the map zooms in.
- **TFT call screen: country borders and the caller's country lit up**: the world map on the 1.9"
  screen shows soft country borders, and the whole country of the station on the air is filled in the
  call colour (orange network, green RF, dim amber for the last heard) instead of only a dot. Very
  small countries keep the orange dot. 2.6 KB more flash, no RAM. From fernandofatech's Community
  Edition (CE commit 228da23), all credit to him.
- **Live View: light map in light mode**: with the light theme the world map is light too (light
  blue sea, off-white land, thin dark borders) instead of a dark block on a white page. The dark
  theme keeps the dark map. Switches at once with the theme button.
- **Live View: transmit time per station**: the Recent callers list shows how long each station
  talked, after the distance ("TG 91 NET · ≈7,365 km · ⏱ 1:44"). Nothing while the call is still on
  air. Idea from fernandofatech's Community Edition (CE commit ea842a6), all credit to him.
- **M17 and D-Star list downloads use our own name**: when the hotspot downloads the reflector
  lists from pistar.uk, it now identifies itself as `esp32-mmdvm-hotspot`, like all our other list
  downloads, instead of the Community Edition's `esp32-mmdvm-hotspot-ce` that came along with the
  ported code. The `-ce` names are for the Community Edition's own builds.
- **Crash after boot or a reconnect fixed** (found and fixed by fernandofatech in his Community
  Edition fork, CE commit f78a48a, all credit to him): the hotspot could restart with
  `assert failed: sys_untimeout ... Required to lock TCPIP core functionality!`. The Arduino host name
  lookup clears the DNS cache from the wrong task on its first call after the network comes up (at
  boot or after an outage), and when the time sync (NTP) was looking up its server at that moment,
  the network stack stopped the hotspot. YSF / C4FM, D-Star, M17, DAPNET and the talkgroup reflector
  links now look up their servers the safe way. For the other connections (MQTT, update check), the
  time sync now pauses while the network is down (`[NTP Task] Network down, time sync paused`) and the
  NTP task does that first lookup itself before it starts the time sync again
  (`Network back, time sync restarted`).
- **Main page shows which hotspot it is**: the heading and the browser tab show the callsign, the
  ESSID and the Location from the Hotspot page ("PD2EMC (15) - Shack") instead of the callsign and
  the hostname, which is esp32-mmdvm on every hotspot. No number with ESSID 0; no Location when it's
  empty. The Location is also what the DMR master shows for the hotspot.
- **UniversalMesh updated** (PD8JO, commit 8e3d318): the library now has an opt-out for its
  automatic config include, which the firmware uses instead of its own build workaround. No change on
  the air or in the firmware size. Also in this version, for the UniversalMesh gateway: the status
  display switches off after 60 s and the button wakes it (our pull request, merged by PD8JO).
- **UniversalMesh v2.0.0-beta.3** (PD8JO, commit 0f2081c): every mesh packet is now signed
  (HMAC-SHA256), with a boot counter against replayed packets. This changes the packet format: hotspots
  and gateways must all run beta.3, an older hotspot no longer registers with a beta.3 gateway. The
  library's receive queue is 8 deep instead of 24 here (2.1 KB internal RAM instead of 6.4 KB).
- **New setting "Mesh hops for DMR"** (UniversalMesh page, Protocol Modes, 0-4, default 0): how many
  times a DMR frame may be repeated in the mesh. With 0 every hotspot and gateway in range still hears
  it, but none of them sends it again, so the gateway no longer puts all DMR traffic on the air a second
  time (its "Fwd Mesh" counter stays still). Raise it only for a hotspot out of direct range of the
  sender. Takes effect at once, no reboot. POCSAG and the mesh registration keep 4 hops.

## 2026-12-13

- **D-Star mode** (ported from fernandofatech's Community Edition fork, all credit to him): D-Star
  is a working mode instead of "soon", with DCS / XRF / XLX reflector links, the reflector list (on the
  Server Lists page as "D-Star reflectors", refreshed every 7 days when the radio is quiet) and a D-Star page.
  Linking to DCS and XRF and hearing calls from a reflector were tested by Fernando; calls from a
  D-Star radio, UR commands and the echo test not yet. Not on the TFT menu yet.
- **Modes switch without reboots**: every voice mode page (DMR, YSF / C4FM, D-Star, M17, P25, NXDN)
  has the same bar at the top: "Make <mode> active", or "<mode> is active" with a green / orange / red
  dot, its state and "Turn off". "Back to DMR" and the reboot buttons are gone.
- **DMR: saving the network applies at once** (idea from fernandofatech's CE fork): the hotspot logs
  out of the old master, sends the new frequency, power and colour code to the modem and logs in on
  the new master, without a restart.
- **DMR: "WRONG PASSWORD" on screen** (from fernandofatech's CE fork) on the TFT, the OLED and the
  main page when the master refuses the hotspot password. The log says at which login step the
  master said no and what that usually means (unknown ID, wrong password, ID already connected).
- **DMR: fewer silent modems on busy talkgroups**: after a call with "TX buffer full" drops, the
  end of the transmission came while the modem still had a full queue, and the next call stayed
  silent until the stall reset. The hotspot now ends the transmission only when the modem has
  played its queue out (at most 5 s). The stall reset also works when the modem takes nothing from
  the very start of a call.
- **POCSAG and DAPNET without reboots**: switching POCSAG on or off and saving the POCSAG or DAPNET
  settings take effect at once. Pages now wait for every mode, as MMDVMHost does: no mode
  transmitting, your radio not transmitting, then 3 s after network traffic / 10 s after RF.
- **Firmware update banner on every page**: when a newer release is out (switch on the Firmware
  page, on by default; closing it is remembered per release). The check runs once after boot and
  then every 6 / 12 / 24 h (setting), only when the radio and the web pages are quiet, and tries
  twice more when GitHub gives no answer (retry idea from fernandofatech's CE fork). The Firmware
  page shows the result in place, no reload.
- **Web: inline dialogs** instead of browser popups (mode bar, SD card format, battery calibration).
- **SD card page: format the card** (FAT32, also above 32 GB, and cards the hotspot can't read,
  such as a Raspberry Pi card), confirmed by typing FORMAT.
- **Hardware page: OLED type numbers** as in Pi-Star / MMDVMHost ("Type 3 / 4 - SSD1306",
  "Type 6 - SH1106"), so Pi-Star users recognise the setting (asked by BI7JTA).
- **Web pages say "YSF / C4FM"**, so owners of a Yaesu radio find the mode.
- **Home page**: the callsign opens its QRZ.com page.
- **Live View**: talkgroup and distance with the caller, more room for the map, and closer zoom
  when the caller is from your own country.
- **UniversalMesh** (by PD8JO): the web pages say UniversalMesh instead of ESP-NOW. The library is
  now v2 from PD8JO's repository, fetched at build time. Hotspots register with their Wijk as
  callsign[-SSID] with the station location. The Mesh Status shows the coordinator (green dot when
  found), the Wijk, where a receiver's DMR comes from, and TX / RX / relayed counts.
- **More free memory**: about 270 KB less flash (built without C++ exception tables, from
  fernandofatech's CE fork), app icons 18 KB smaller (CE), and almost 6 KB more free internal RAM: the
  call history (CE), D-Star buffers, boot logo and POCSAG / DAPNET history now live in PSRAM, or only
  while needed.

## 2026-12-12

- **Web flasher: ETH-Elite installs boot again**: since the bigger NVS of 2026-12-08 the ETH-Elite
  USB image still put the firmware at the old address (0x10000, now inside NVS), so a fresh install
  from the web flasher did not start ("No bootable app partitions"). The image is now built with the
  addresses from the partition table (boot selector 0x1E000, firmware 0x20000).
- **USB flash keeps the settings**: PlatformIO wrote the boot selector at 0xE000, which is inside
  our NVS (0x9000-0x1E000), so each USB upload wiped part of the saved settings (the active mode came
  back OFF). It now goes to the otadata partition at 0x1E000.

- **No more silent modem on busy talkgroups (all boards)**: after a few minutes of unbroken
  transmission (one caller after another on TG 91) the modem could keep "transmitting" without any
  audio until a mode switch. Frames now go to the modem only when it reports room in its DMR queue,
  as MMDVMHost does, instead of on a fixed 55 ms timer. Tested through the WorldNet: unbroken
  transmissions of over 6 minutes, audio all the way.
- **Stuck modem is reset automatically**: the modem could still stop playing out audio after a
  long busy stretch (the radio showed a full signal but no audio and no name, until a mode switch).
  With the modem-paced feed this is now visible: it stops taking frames. When it takes fewer than
  15 frames in 3 seconds while frames wait (normally about 50), the hotspot resets the modem's radio
  chip the way a mode switch does and logs `[MODEM] TX stalled - ... resetting the modem`. At most
  once every 10 seconds.

- **Caller names: 2000 callers remembered (was 100)**: on a busy talkgroup every caller not in the
  small cache was looked up again - in the SQLite database on the SD card, or without SD card over
  HTTPS at RadioID.net, during the call. The cache now holds 2000 callers in PSRAM (the one heard
  longest ago makes room), so regular talkers are looked up once per uptime. Stored as plain text
  in PSRAM instead of short Strings, which took internal RAM the Wi-Fi needs. Without PSRAM: 100
  callers as before.

- **Network check when BrandMeister goes silent**: on Wi-Fi the hotspot could stay "connected" while
  nothing got through any more (no BrandMeister, no web page), and the Wi-Fi monitor saw nothing
  wrong. Now when the master stops answering, a `[NET]` line in the log shows the link (RSSI,
  channel, access point, IP, gateway), the internal RAM and whether the router answers. When a full
  login round fails and the router does not answer either while Wi-Fi still says connected, Wi-Fi is
  dropped and connects again; after 2 such reconnects without result the hotspot restarts (never in
  the first 10 minutes). When the router answers, it's the master or the internet: nothing is done.
- **One caller at a time on the air**: on busy talkgroups BrandMeister can send two calls at once;
  their frames used to be mixed into one transmission, and voices went quiet or garbled. The call
  that is on the air now keeps it until its end (or 0.5 s of silence); the other caller's frames are
  dropped and counted in the log.
- **USB log**: every line starts with the uptime (`[00:12:24]`, `[1d 03:04:05]` after a day), and
  arrows and dashes are plain ASCII (`->`) so every terminal shows them right.

## 2026-12-11

- **Server lists only download while the radio is quiet, plus a new Server Lists page**: after half
  an hour on the main page the hotspot could stop putting BrandMeister audio on the air, hang the web
  page and reconnect to BrandMeister. The likely cause: the main page call list started the big HTTPS
  download of the BrandMeister talkgroup list (and, when it failed, again every 10 minutes) during
  calls, which took the internal RAM the DMR network needs. Now every list (DMR masters, BrandMeister
  talkgroups, XLX, YSF, FCS, M17, P25, NXDN) goes through one gate before it downloads: only when the
  radio has been quiet for 5 s (no call, modem not on the air, no mode switch, no POCSAG), the network
  is up and enough internal RAM is free, one list at a time with a pause between two. A failed download
  waits 10 min, 30 min, 1 h, 3 h, then 6 h before the next try. The main page only loads the talkgroup
  names from the copy in LittleFS, never from the internet: the download is for the DMR page and the
  new **Server Lists** page (System menu, every board), which shows each list's size, date and state
  (why it waits, HTTP errors, the next try) with a Refresh button per list and "Refresh all". Optional
  switch there, off by default: **Pause DMR during list downloads**, which logs out of the DMR
  network before the first download and logs in again a few seconds after the last one (at most
  3 minutes). Not with ESP-NOW or when another mode is active.
- **BrandMeister talkgroup names** (the talkgroup list from fernandofatech's Community Edition fork,
  all credit to him): the list of every BrandMeister talkgroup is downloaded from
  api.brandmeister.network, cached in LittleFS (`/bm_tg.bin`, when there is room) and refreshed every
  7 days. The call list shows the name next to the number ("TG 91 Worldwide"), the DMR page shows the
  name of the last talkgroup you called, and a new "BrandMeister Talkgroups" card lists them all by
  region with a search. Names are only shown when the DMR network is a BrandMeister master (other
  networks number their talkgroups differently). CE's RadioID private-call lookup is not part of this.
- **DMR server list downloaded, like the other modes**: the DMR page's server dropdown now uses
  pistar.uk DMR_Hosts.txt (about 345 Homebrew masters), cached in LittleFS (`/dmr_hosts.bin`) and
  refreshed every 7 days. XLX reflectors are left out (they have their own list). Until it's loaded,
  or when the download fails, the built-in list is used, now CE's newer list of 58 masters (from
  fernandofatech's Community Edition fork). The dropdown is grouped by network (BrandMeister, TGIF,
  FreeDMR, ADN Systems, SystemX, DMR+, other Homebrew) and the page has a **Port** field: picking a
  server fills in its port and the network's public password, or says that BrandMeister / TGIF need
  your personal hotspot password. The setup wizard lists the BrandMeister and TGIF masters.
- **NXDN and P25 modes** (ported from fernandofatech's Community Edition fork, all credit to him):
  the placeholders are replaced by the real modes. Each links one reflector, and the reflector number
  is the talkgroup, as NXDNGateway / P25Gateway do. The voice is never transcoded: frames from the
  radio go to the reflector and frames from the reflector are rebuilt for the radio (MMDVMHost
  NXDNControl / P25Control logic). New "NXDN Mode" and "P25 Mode" pages: make the mode active, pick a
  talkgroup from the list (search, favourites) or type a number or host, RAN (NXDN) / NAC (P25), TX
  level and hang time, link state and last callers. Reflector lists come from pistar.uk; NXDN callers
  are looked up on radioid.net and P25 callers through the DMR lookup (P25 ids are DMR ids). CE's
  host test for both (125 checks) passes against this tree. Not tested with an NXDN or P25 radio yet,
  and not on the TFT menu yet: pick the talkgroup on the web page.
- **FCS rooms in YSF mode** (ported from fernandofatech's Community Edition fork, all credit to him):
  FCS is the other System Fusion reflector network. The YSF page has a new "FCS rooms" card: type a
  room number (00450 or FCS004-50), or search the room list by name or server, with favourites. One
  reflector at a time: linking an FCS room replaces the YSF reflector and the other way round. The
  radio side is the same as YSF; only the packets differ (PING every 800 ms, 130-byte data packets,
  CLOSE to leave), as G4KLX YSFGateway FCSNetwork. Room names come from pistar.uk FCS_Hosts.txt;
  any room can be linked by number when the list can't be loaded. CE's host test (172 checks)
  passes against this tree. Not on the TFT menu yet: link FCS rooms from the web page.
- **DMR "Only my DMR ID" (self only)**: new switch on the DMR page (NVS `dmr_self`, off by default),
  as MMDVMHost `SelfOnly=1`. When it's on, only calls from your own DMR ID (or the 9-digit ID with the
  ESSID that the hotspot logs in with) go from the radio to the network. Other radios near the
  hotspot stay local, and the log says "RF user ... rejected (self only)". Data calls (SMS, GPS)
  follow the same rule.
- **DMR BER sent to the network**: RF voice bursts now carry their bit error count in DMRD byte 53,
  as MMDVMHost does (the bits Golay(24,12) and Golay(23,12) correct in the three AMBE frames, 0..141),
  so the master gets the real signal quality instead of 0. The AMBE
  frame layout and PRNG come from fernandofatech's Community Edition fork (`src/mmdvm/dmr_ambe.cpp`).
- **BER for network calls too**: the call list on the web page now shows a BER for other people's
  calls, as Pi-Star does. It's counted the MMDVMHost way: the AMBE bit errors of every voice burst
  that arrives (lost packets are not counted). It updates during the call, and the
  "Net→RF ended" log line shows it.
  Expect 0.0% for most callers: MMDVMHost repairs the voice before it sends it, so a bad radio signal
  on the other side only shows on their own dashboard.
- **Loss column in the call list**: for network calls, the share of voice packets that never arrived
  (as MMDVMHost's "x% packet loss"). This is the number that shows a caller with a bad connection.
  The "Net→RF ended" log line shows it too.
- **BER of your own radio now measured as MMDVMHost**: from the AMBE bit errors of the voice (141
  bits per burst), the same count that goes to the network and is used for network calls. Before, it
  came from the sync, EMB and header bits. Values can differ a little from older firmware.
- **DMR SMS and GPS through the hotspot** (ported from fernandofatech's Community Edition fork, all
  credit to him): data calls now pass both ways, as in MMDVMHost DMRSlot. From the radio: CSBKs (not
  BS activation) and data headers with a good CRC start a data call with a new stream ID; the header's
  block count says how many rate 1/2, 3/4 and 1 blocks follow. From the network: data bursts get this
  hotspot's colour code and MS data sync. BrandMeister SMS (262993) and GPS to APRS work through the
  hotspot. The log (and the TFT screen) shows "SMS / data" with source and destination. CE's host tests
  for the data header, CSBK and CRC pass against this tree.
- **Build Date shows the real build time**: it came from `__DATE__`/`__TIME__` in files the build
  reused unchanged, so a fresh firmware could show a time hours old. Now one small file
  (`src/system/build_info.cpp`) that `build-firmware.sh` and every PlatformIO build compile again.
- **Talker Alias now sent the way MMDVMHost does it** (users heard the voice drop out while the call
  stayed on the radio). Only every second superframe carries a piece of the alias; the others now go
  out exactly as they came from the network (before, the hotspot replaced their embedded signalling
  with its own rebuilt call info). When the caller sends a Talker Alias of their own, ours stops for
  the rest of the call instead of overwriting it. As MMDVMHost 7a33bc4. **Now off by default**, like
  MMDVMHost (`TalkerAlias=0`): new NVS key `dmr_ta_on`, so a hotspot that had it on from the first
  beta starts with it off too. Switch it on on the DMR page.
- **DMR network audio: no more gaps when a packet is late or lost** (dropouts reported by users: the
  call stays up but the audio stops and comes back). MMDVM_HS switches its transmitter off as soon as
  its TX buffer is empty; it does not send idle frames. Network calls started without any cushion, so
  one late WiFi/BrandMeister packet dropped the carrier and the radio only picked the call up again at
  the next sync. Now as MMDVMHost (`[DMR Network] Jitter=360`): 360 ms (6 voice LC headers) in front of
  every network call, lost bursts filled with silence, and 360 ms of silence when packets stop in the
  middle of a call (up to 1.4 s).
- **TX time limit** (MMDVMHost `[General] Timeout`, ported from fernandofatech's Community Edition
  fork): a transmission from the radio longer than the limit stops going to the network until PTT is
  released, in DMR, YSF and M17, so a stuck PTT doesn't block a talkgroup or reflector. Modem page,
  "TX time limit (s)": default 180, 0 = off (NVS `rf_tot`). When it cuts in: a log line and, on TFT
  boards, a 4 s notice on the screen (new `tftNotify()`, also from CE).
- **M17 mode** (ported from fernandofatech's Community Edition fork, all credit to him): links to M17
  reflectors (mrefd), radio and network voice, a parrot test, and the reflector list from pistar.uk.
  From the radio: destination `M17-XXX M` links that reflector and module, `UNLINK` unlinks, `ECHO`
  plays back. Web page *Modes > M17 Mode*: reflector picker, host typed by hand, parrot test, suffix,
  TX level, auto link. Needs MMDVM_HS firmware with M17 (1.6+). Tested in CE with a reflector and the
  parrot round trip on the air; a call keyed up from a real M17 radio is not tested yet. Core: frames
  with their own modem command (`txCmd` 0) and the M17 status bit `0x80`. MMDVMHost dropped M17 in July
  2025; the flow follows its last version with M17.
- **BrandMeister shows the hotspot as "ESP32_Hotspot (MMDVM)"**: the login (RPTC) Software field is
  now `MMDVM_ESP32_Hotspot` instead of `MMDVM_MMDVM_HS`, so the device list on BrandMeister tells this
  firmware apart from a Pi-star / WPSD MMDVM_HS hotspot.
- **DMR: modem no longer drops out of DMR mid-call** (reported by BI7JTA: DMR LED unstable, broken
  audio, "pi-star stays in DMR, the ESP32 stops DMR at once"). MMDVM_HS falls back from DMR to IDLE
  when it gets no `GET_STATUS` for 2 seconds. The firmware only asked while network audio was queued,
  so a radio call longer than 2 s (and idle time) hit that watchdog: the modem left DMR mid-call and
  lost frames until the next sync. The DMR task now sends `GET_STATUS` every 250 ms like MMDVMHost
  (fire and forget, the reply is dropped by the receive parser).
- **Talker Alias to the radio**: network calls now carry the caller's callsign and name from the
  lookup as DMR Talker Alias, so a handheld without the caller in its contacts
  shows who is talking instead of only the DMR ID. Per call one side owns the alias: with a lookup
  result the hotspot rebuilds the embedded LC of voice frames B-E for the whole call (alternating
  normal LC and the alias pieces, so late-entry radios still get the call), and the caller's own
  Talker Alias is not passed on, so pieces from two sources can't mix on the radio. Without a lookup
  result the stream passes through untouched. Up to 27 characters (ISO-8859-1). Switch: DMR page,
  "Send name as Talker Alias" (`POST /api/dmr-ta?on=0|1`; off by default, see above). Needs a radio
  that shows Talker Alias (e.g. AnyTone).
- **M17 placeholder mode** (like D-Star/P25/NXDN): mode 7 / enable bit 0x40 in the mode core, NVS
  `mode_m17`, "M17 Mode (soon)" menu entry and `/mode-m17` page. Not functional yet.

- **Network audio: MS sync on air - TYT MD380 now decodes in a simplex channel** (issue #22, reported
  by BI7JTA). Network bursts went to the radio with whatever sync pattern their source sent, often BS
  (repeater) sync. Strict radios like the MD380 ignore BS sync on a simplex channel, so they only
  decoded the hotspot on a duplex channel; the AT-878 accepts both and hid the bug. Every voice-sync
  (frame A) and data-sync burst now gets the MS sourced sync before it goes to the modem, as
  MMDVMHost does (`CSync::addDMRAudioSync/addDMRDataSync`). New helper `dmrSetMsSync()` in
  `dmr_encode`.
- **Network audio drops ("Net RX sequence gap")** (issue #22). The DMR task read only one UDP
  datagram per pass (10 ms delay + modem work, longer during stalls), so lwIP's small UDP receive
  queue could overflow and drop single packets, which showed up as one-packet sequence gaps. All
  waiting datagrams are now read each pass (up to 32). The gap log no longer blames only the
  network: it can also be the hotspot dropping them. It is now shown only with modem debug on: an
  occasional missing packet is normal and causes no audible drop, so it only worried users.

## 2026-12-10

- **Battery: shut down on an empty cell, USB from the port, no-cell detection** (TFT boards; ideas
  from Meshtastic's power code, as in **fernandofatech's Community Edition fork**,
  github.com/fernandofatech/esp32-mmdvm-hotspot-ce).
  - **Empty cell:** 10 readings in a row (20 s) under 3.30 V (the curve's 0 % point) on battery and
    the screen shows "Empty, shutting down", the log and MQTT get it (`battery_shutdown` event), and
    the hotspot goes into deep sleep with the modem held in reset and the display power off; either
    button wakes it. Consecutive readings only: one good reading, USB or no cell resets the count,
    so a stray low reading never triggers it. Before, a flat cell ran into brownout reboot loops.
  - **USB detected by the port:** on the S3 the USB-Serial-JTAG port says when a computer is on it,
    so a full cell on a computer port is never taken for battery. A wall charger still goes by the
    voltage, with the same hysteresis.
  - **No cell fitted** (averaged reading under 2.60 V): shows USB, no low warning, no shutdown.
- **Log: why the hotspot last restarted** ("Brownout", "Task WDT"...) at boot, and free memory
  every 30 minutes, so a slow leak shows as a trend before it ends in a reboot.

- **Battery calibration without opening the case** (TFT boards; a commercial-unit user's full
  battery showed 85 %). The ESP32-S3 ADC and the 1:2 divider read a few % low per unit, so a full
  cell under the hotspot's ~150 mA load (~4.12 V) read ~4.02 V. New: charge it full, unplug USB,
  choose **Battery is full** - on the TFT menu's new **Battery** page (charge, voltage, calibration,
  "Battery is full" / "Reset to default") or on the web System Info page next to the battery
  reading. After 30 s settling the device averages a minute of readings and stores
  factor = 4.15 V (the curve's 100 % point) / reading; only 0.97..1.06 is accepted (else "not
  full?"), and plugging USB in during it cancels. Stored in its own NVS namespace (`hwcal`), so a
  factory reset keeps it - it belongs to the hardware. No multimeter needed: the known voltage of
  a full cell is the reference.
  API: `GET/POST /api/battery-cal` (`action=full|reset`).
  - **Also learns by itself** (from **fernandofatech's CE fork**, commit 2801ac4 "each unit learns
    its own 100 %", which fixed the same report): unplugged after 3 h or more on USB = the charger
    has finished, so the same measurement runs automatically. Averaged with the factor already in
    use (one not-quite-full charge only moves it half-way; follows the cell as it ages); outside
    the 0.97..1.06 window it's skipped quietly. Differences from his version: we keep one gain
    factor (corrects the whole range, the 10 % warning too, and the voltage shown) instead of
    stretching the curve's top, and keep the by-hand button + TFT page. Settle time raised from
    30 s to 2 min, as his (the voltage keeps dropping for minutes after unplugging) - ~3 min total.
    Calibration shows its source: "by hand" or "learned".
  - **Multimeter value (web only, for DIY boards):** System Info > "Advanced: I measured the cell
    with a multimeter" - USB unplugged, enter the cell voltage; factor = meter / reading, at any
    charge level, accepted 0.90..1.10. The most exact calibration, so the automatic learning leaves
    it alone afterwards (until "Battery is full" or "Reset to default"); shown as "measured". Not on
    the TFT (a number picker with the knob for the few who can reach the cell) and not for the
    commercial unit (that would mean opening the case). API: `action=measured&volts=4.07`.
  - **Readings during RF transmit are skipped** (idea from **fernandofatech**, Community Edition): TX current sags the
    cell, so the % dipped on every call and a calibration running during calls averaged the sag in.
    While the modem is on the air (any voice mode, POCSAG, CW ID) and 3 s after, the battery value
    is held; a calibration collects its minute of readings outside TX (busy traffic just makes it
    take longer). The modem stays on during calibration on purpose: the 4.15 V reference and the %
    curve are the voltage under the hotspot's normal load.

## 2026-12-09

- **New "Live View" web page** (nav link next to Home): the TFT caller screen - world map,
  dashed great-circle arc to the caller's country, caller info panel - redrawn in the browser
  from the same data `/api/dmr-activity` already carries, instead of mirroring the TFT/OLED
  framebuffer. Sharper than a bitmap mirror at any screen size, and it brings the map to
  OLED-only boards for the first time (they have no map on-device today).
  - World map is now generated (`tools/make_worldmap.py` + Natural Earth data) as one SVG path
    per country (ISO alpha-2 -> path), not the TFT's small fixed-resolution 1-bit bitmap - crisp
    at any zoom level, web-only (the TFT's screen is too small for the extra detail to read).
    Drawing every country's path together is both the land fill and the borders (a shared edge
    between two countries reads as a line).
  - **The caller's own country lights up (filled + outlined) while a call is in progress**, and
    the auto-zoom's bounding box now includes the caller's whole country (its significant pieces,
    shifted across the date line as needed) instead of just the two arc endpoints, so a large or
    split country (Alaska, Russia) doesn't get its top cut off when zoomed in. Technique from
    **fernandofatech's Community Edition fork** (github.com/fernandofatech/esp32-mmdvm-hotspot-ce)
    - he built the same idea independently for his own `/live` page; credited in
      `tools/make_worldmap.py` and `live.h`.
  - Auto-zoom: when the hotspot and caller are close together (<14 degrees apart, roughly
    1500 km), the view zooms to fit both instead of showing two dots side by side on a
    whole-world map; farther-apart calls still show the full arc.
  - Approximate great-circle distance shown next to the talkgroup/mode line (country-centroid
    based, not the caller's actual city - no city database or geocoding lookup involved).
  - Recent Callers sidebar (last 6), a full-width current/last-heard caller strip, and a
    fullscreen button (hides the nav bar, keeps the footer, fits without scrolling).
  - `getDmrActivityJson()` extended with `slot`/`state`/caller `lat`/`lon` and top-level
    `ownLat`/`ownLon` - additive fields, the existing Recent Activity widget is unaffected.
  - The country name -> lat/lon lookup used by the TFT's call screen moved out of its
    `BOARD_HAS_TFT`-gated code into `src/system/system_worldmap.cpp`, so it's usable from the
    (always-compiled) web handler too.
  - A traveling "packet" dot animates along the arc (SVG `animateMotion`/`mpath`, no per-frame JS
    cost), direction-aware: caller -> you for a network/RX call, you -> caller when it's your own
    radio transmitting - another fernandofatech CE fork technique. First landed with a bug:
    restarting the animation on every ~1 s poll reset it before its 1.8 s lap ever finished, so it
    never got past roughly the halfway point; now only restarts when the arc itself changes.
  - **Optional sharper world map**, fetched directly by the *browser* (not the device): coastlines
    and borders are quite blocky at the embedded 110m resolution once auto-zoom focuses on one
    country, but the sharper 50m version is ~10x bigger (~132 KB -> ~1.26 MB raw), so it isn't
    shipped in the firmware. `tools/make_worldmap.py` now also writes a pre-gzipped
    `images/worldmap_hd.json.gz` (~410 KB) from the same 50m data already downloaded for country
    label positions; `live.h` renders the embedded low-res map immediately, then - if the browser
    supports `DecompressionStream` - fetches and swaps in the hi-res version in the background,
    silently keeping the low-res one on any failure (offline viewer, blocked, old browser). Nothing
    is stored or served by the device itself, only the viewer's browser ever needs it.
  - **Light on the hotspot** (fernandofatech CE fork technique, his `/live` does the same): the
    world map (~132 KB) was written into the page itself, so every load/refresh of `/live`
    streamed it from the ESP32 again, uncompressed. Now the map is a gzipped script in flash
    (`/js/worldmap.js`, 49 KB, generated by `tools/make_worldmap.py`) and the page's script is
    its own file (`/js/live.js`, `src/web/include/live_js.h`, plain JS, no build step); both are
    sent with a one-year `immutable` cache header and linked as `?v=<hash of the content>`, so a
    browser downloads them once and again only when they change. The page itself is now small.
    Side effect: ~83 KB less flash. `/api/dmr-activity` is now built at most every 700 ms and the
    same copy handed to every screen polling it (Home, Live View on a TV, a phone...), instead of
    one full build per request. Polling already paused while the tab is hidden.
- **TFT: one top bar, on every screen.** Previously the main call screen had its own custom top
  bar (callsign, state badge, battery + status icons, no clock) while the other 18 screens used a
  shared `drawHeader()` with a different layout (page title, badge only on some screens, a clock
  instead of battery/icons). Unified into one `drawHeader()`: state badge, battery and status
  icons always shown, and the only thing that varies is the left text - the station callsign on
  the main screen, a short page title everywhere else.
- **TFT: page-indicator dots**, one per rotation page (call/last-heard, Recent Calls, Today,
  Status), the current one lit - idea seen on fernandofatech's CE fork screen. Two bugs found
  getting them to actually show: they only fired from `drawPage()`, which a live call bypasses
  entirely via `drawVoiceActivityScreen()`'s direct call into `drawCallView()` - moved into
  `drawCallView()` itself so both paths draw them; and they first landed inside the footer's own
  text row (same height, same horizontal centre as the hint text below), effectively camouflaged -
  moved to their own clear row above the footer.
- **TFT: discoverability hints added to the only four screens that had none** (Menu, Recent
  Calls, Today, Status) - confirmed by grepping every existing "Push="/"Hold="/"turn:" hint in the
  file first. The menu itself never said how to use it; the three rotation pages never mentioned
  that holding opens the menu at all.
- **TFT: `drawFooter()` (firmware version + battery) removed entirely**, on every screen it was
  on - battery is already always shown in the unified top bar now, and the version number wasn't
  worth a dedicated row on its own.

## 2026-12-08

- **DMR Net->RF audio drops ("no voice every few seconds") - diagnosed and fixed**: several things found
  while chasing a live report of recurring audio gaps on ETH-Elite, in order found:
  - `dmrModemTxSpace()` (the GET_STATUS poll added by PR #5's flow control): its reply buffer was only 32
    bytes, smaller than a full DMR data frame (37 bytes), so a real RF frame landing inside the 30 ms poll
    window got truncated and silently discarded instead of being handed to `handleRfFrame()`. Fixed: buffer
    grown to 40 bytes, DMR_DATA frames seen during the poll are now dispatched properly instead of dropped.
  - The POCSAG-active reset of `modemRxPtr` had no RF-activity guard (could wipe a frame mid-reception);
    gated on `!dmrRfRxActive && !rfCallBusy()`.
  - `DMR_TX_FLOW_CONTROL` temporarily set to `0` (legacy fixed-55ms TX pacing) while narrowing down the
    cause - **still 0**, see todo.md "DMR Net->RF audio pacing" for the plan to re-enable it now that the
    real causes below are fixed.
  - The actual Net->RF TX ring buffer (`enqueueTxFrame`/the `enqueue` lambda in `processDMRDPacket()`) had
    **zero logging on a full-buffer drop** - `addLogMessage()` now reports `"[DMR] Net->RF TX buffer full -
    dropped N frame(s)"` (throttled to 1/sec) instead of silently discarding.
  - Added real-loss visibility: the Homebrew/DMRD packet's sequence number (`packet[4]`) was parsed but
    never checked. Now tracked per ongoing transmission and logged as `"[DMR] Net RX sequence gap: expected
    X, got Y"` when the network actually drops/reorders a packet - capped to gaps <= 20 so a legitimate
    stream restart (seq resets near 0, e.g. a quick re-key) isn't misreported as 100+ lost packets.
  - **Root cause, confirmed on air**: almost all of the loss was (a) WiFi power-save (`WIFI_PS_MIN_MODEM`,
    the "balanced" power profile default) delaying/dropping inbound UDP frames, and (b) NVS settings memory
    completely full so the Power Profile change itself silently failed to save (`[Settings] ERROR: could
    not save pwr_mode (NVS full?)`, see the NVS entry below). Neither the TX buffer nor the status-poll bugs
    above were the dominant cause on this device, but both were real bugs worth fixing regardless.
  - Power Profile default changed from "balanced" to **"performance"** (no Wi-Fi power-save) for new/erased
    devices - this is now the one that should be used on a hotspot that's actually relaying live audio.
- **NVS (settings memory) grown 20 KB -> 84 KB** on all four board partition tables (`ethelite_16MB`,
  `tft_16MB`, `s3_oled_16MB`, `s3_oled_8MB`), taking the extra space from spiffs (16 MB boards: spiffs
  shrinks by 64 KB; 8 MB board: same). This is the same 20 KB NVS flagged as a risk back on 2026-12-04/05
  (todo.md "0e. Settings memory (NVS) full") - it has now actually been seen full in the field on a
  production ETH-Elite unit (settings writes failing silently, incl. the Power Profile change above).
  Needs a full erase + reflash per device (same as the app/spiffs partition change earlier today) -
  settings are wiped, reconfigure WiFi/DMR ID/callsign etc. afterwards.
- **New flash layout - one full USB install needed**: the 16 MB boards (ETH-Elite, S3 OLED,
  T-Display-S3, commercial 1.9" TFT) now share one layout:
  app0/app1 6 MB each, LittleFS ~3.9 MB. The 3 MB slots were getting tight (firmware ~2.7 MB);
  the TFT boards no longer mirror the seller's factory layout. Every board (including the 8 MB
  S3 OLED / Ulanzi and the T-Watch) also gets a 64 KB `coredump` partition at the end of flash, so
  crash dumps can be read after a panic; LittleFS shrank by 64 KB on those to make room (8 MB: 1.875 MB,
  T-Watch: 128 KB). OTA cannot resize partitions: everybody needs one full install from the web
  flasher (settings are erased); updates over the air work as usual afterwards. The web flasher now
  says so. `board_upload.maximum_size` of the `s3-oled-16mb` envs raised to 6 MB.
- **Multi-mode core and YSF (System Fusion)** (PR #12, fernandofatech): one voice mode - DMR or
  YSF - active at a time, switched without a reboot. Full YSF reflector protocol (YSFP/YSFD/YSFU)
  with relink, the public reflector list (search, favourites, country grouping), late-entry
  callsigns, a radioid.net name lookup. DMR parks itself (RPTCL, standby) while YSF is active and
  reconnects at once when switched back. D-Star, P25 and NXDN stay as placeholders.
- **XLX reflectors as a DMR network** (idea from fernandofatech's Community Edition fork, credited in
  the source headers): `xlx_logic.h` (pure protocol logic, module<->TG mapping, reflector
  number/host-line parsing) and `system_xlxdir.cpp/h` (reflector list from pistar.uk's XLXHosts.txt,
  cached in LittleFS); a web "XLX Reflector" card with a real "Browse..." search modal instead of an
  invisible HTML5 datalist. A real protocol bug found along the way: xlxd's post-login RPTACK is a
  bare 6-byte "RPTACK", not the 10-byte (4-byte ID) ack every other RPTACK handler assumed - relaxed
  to >=6 bytes (>=10 only for the login ack that actually carries the salt), safe for
  BrandMeister/TGIF too. Reflector list caching (both YSF and XLX) now does a cheap HTTP HEAD before
  a 7-day-stale re-download and skips the full GET when the source file's size hasn't changed.
- **Web: full-screen TFT/OLED live view**: a small expand button (⛶) on the home page's TFT/OLED
  live canvas reparents it into a full-viewport overlay (same element and draw loop, no duplicate
  polling); closes via ×, background click, or Escape. OLED: added a runtime-switchable controller
  setting (SSD1306 / SH1106) for generic/clone modules that ACK the same I2C address but use an
  incompatible chip (symptom: web preview works, physical screen stays blank).
- **Web pages now sent in pieces instead of one big String** (PR #15, fernandofatech): large pages
  used to build one 40-60 KB `String` before sending, which can fail to grow on a fragmented or
  non-PSRAM heap; now streamed to the client in ~4 KB chunks as they're built.
- **Web: escape saved values in input fields and Wi-Fi/log JSON** (PR #16, fernandofatech) - a
  saved value containing `"` or `<` could otherwise break page HTML or JSON structure.
- **Stability** (PR #17, fernandofatech): fixed a firmware upload that could cut off midway, an SD
  card search that could hang, a race in the caller-info cache, and other restart-causing issues.
  Status JSON no longer emits a trailing comma when the SD card is disabled.
- **Wi-Fi scan fix** (PR #11, fernandofatech): scanning for networks while not connected no longer
  gets aborted by the hotspot's own reconnect attempts.
- **Wi-Fi: join a saved network at boot** (PR #14, fernandofatech) when `WiFi.begin()` is refused
  at once instead of giving up.
- **OTA: download right after a restart** (PR #13, fernandofatech) when HTTPS has no memory to do
  it beforehand (HTTP -5); bootlogo download/extract also fixed while the modem is busy.
- Web menu: **Modes** now lists the working modes first (DMR, YSF, POCSAG), then a separator and
  D-Star / P25 / NXDN grayed out with "(soon)"/"(not implemented yet)" instead of reading like any
  other disabled-but-real mode - same fix on the TFT Mode screen, which also now scrolls instead of
  cramming all 6 rows in.
- Web login: replaced the browser's native HTTP Basic Auth popup with our own styled login page and
  a session cookie - also adds a proper "log out", which Basic Auth never had.
- OLED/TFT boards: the Services card now shows "TFT" instead of a meaningless "OLED: disabled" on
  boards that never had an OLED to begin with.
- Commercial 1.9" TFT hotspot: moved to its own dedicated board profile and build
  (`board_tft_commercial.h`, `tft-commercial`) - correct knob, modem and screen pins out of the box,
  no longer sharing a profile with the bare LilyGO T-Display-S3. README/HARDWARE.md updated:
  "fully supported", not an early test.
- The manufacturer note moved out of the main README into its own `MANUFACTURER-NOTE.md`, linked at
  the top - full story stays one click away without greeting every new reader with it first.
- `build-firmware.sh` now runs PlatformIO with `--disable-auto-clean` (it otherwise wipes all of
  `.pio/build` on checksum changes, which include every file under `src_dir` - the whole repo here).

## 2026-12-07

- **TFT menu**: grew from a 3-item placeholder (System / Send CW ID / About) into a real menu -
  Radio setup, Wi-Fi networks, Web page (QR code), Power profiles, Firmware update (check/install/
  reboot from the knob), Brightness and Rotate 180 moved in, Disconnect talkgroups, a Today page
  and a Recent Calls screen. Long-press toggles the menu from anywhere; a scrollbar appeared once
  it grew past 5 rows. Several of these are from **fernandofatech's Community Edition fork**
  (github.com/fernandofatech/esp32-mmdvm-hotspot-ce), credited in the source headers:
  - The **idea and layout** of the Radio setup, Wi-Fi networks and Web page (QR code) screens.
  - **Wi-Fi networks** (search, on-screen keyboard, join, save to a slot) is Fernando's own code
    from that fork, taken over with his work credited (adapted here: no translations/privacy mode,
    our slot-switch request, a status line instead of his pop-up).
  - **Power profiles** (performance/balanced/saver): idea and all three profiles from his fork,
    reimplemented here.
  - The **Today page** (calls, airtime, longest call, busiest talkgroups) is also his code from
    that fork, taken over with credit (his fork has it in the menu; here it's a page in the
    rotation after Recent Calls).
  - **Brightness** and **Rotate 180** as cycle-in-place menu items: idea from his knob menu
    (own implementation).
  - **Firmware update** from the TFT menu (check/install/reboot with the knob): idea from his
    on-device updater, built on this project's own OTA code.
- **ESP32-S3 DevKit + MMDVM board** support added (OLED, no Ethernet/SD) - a bare devkit wired to a
  separate MMDVM modem board, for builders without an ETH-Elite. 16 MB and 8 MB flash variants, each
  with their own OTA file (confirmed the two flash sizes are not byte-compatible over OTA).
- **TFT colour boot logo pack**, auto-discovering gallery, ZIP install from the web page. Fixed a
  pre-existing bug where the bootlogo ZIP download silently truncated anything over 512 KB.
- **DMR Net->RF flow control** (PR #5, fernandofatech): paced against the modem's own queue space
  (`GET_STATUS`, `DMR_TX_FLOW_CONTROL`) instead of a fixed timer, so a long network call stays clean
  instead of running the modem's buffer dry; backs off while RF is active and never drops modem
  input.
- **Disconnect talkgroups (4000), one at a time** (PR #10, fernandofatech): a button that sends the
  4000 key-up itself, for radios with no 4000 contact (one-channel/simplex setups). Optional "one
  talkgroup at a time" mode drops the old TG automatically when the radio calls a new one - also in
  the TFT menu now.
- **Modem reset by its RESET pin at every start** (PR #9, fernandofatech): a more reliable modem
  init than relying on the STM32's own power-up state.
- Commercial TFT board split into its own board profile (ahead of its 2026-12-08 dedicated build).
- Build: firmware version moved into its own header (changing it recompiles one file + link, not
  the ~60 files that include `config.h`); the unused ETH-Elite PlatformIO compile skipped.
- Docs: TFT screen and knob, Talkgroups card, new API endpoints.

## 2026-12-06

- **Web flasher went live**: pick ETH-Elite or a TFT board, install straight from the browser
  (Chrome/Edge, ESP Web Tools) - logo, favicon and link preview; ETH-Elite and TFT set as the
  default device per board family; Improv Wi-Fi provisioning over USB serial (no more default
  Wi-Fi credentials baked into the firmware). USB flashing guide for the commercial 1.9" TFT
  hotspot.
- **Setup wizard**: everything a brand-new hotspot needs on one page.
- Docs: install via the web flasher, supported boards/firmware files, factory restore steps, DMR
  Database link, corrected first-time setup steps.
- TFT: Recent Calls screen added to the on-device page cycle, bigger rows with the caller's first
  name.
- TFT knob: pins wired into the board profile, so turning it actually works end to end (encoder
  support itself landed 2026-12-05).
- Modem: fixed a stale "NO MODEM" badge, added a safe periodic retry.
- Time settings: saved values actually used (the time zone dropdown had no effect before).
- DMR: TGIF added to the known server list and the TFT network label; TX level fixed to the saved
  setting (default 128) instead of a hardcoded 0xFF - radios had been decoding the hotspot's audio
  badly.
- Fixed a call-list JSON bug with control characters in it; board choices now shown per firmware
  file; personal example data removed from the setup wizard and comments.

## 2026-12-05

- **DMR RF->Net**: calls from the user's own radio are now sent on to BrandMeister (Homebrew DMRD)
  - the other direction of what the hotspot already did. Direction shown in call history, bit error
    rate per call (from bits with a known value), late entry from the embedded LC, and RF calls now
    also flow through the ESP-NOW relay. A "DMR test transmission" web button sends the hotspot's
    own ID to TG 9 / TS2 for about 2 seconds of silence, to check the RF path without a radio.
- **Board profile system introduced**: ETH-Elite, then the bare LilyGO T-Display-S3, as the first
  two board profiles sharing one codebase (continuing from 2026-12-04's `board_profile.h`).
- **TFT rotary encoder** (commercial board) + web control, one input event channel shared by
  buttons, the encoder and the web "Control" buttons.
- TFT web controls: display power + Dim/Mid/Full brightness on the home page; screen timeout.
- TFT status icons bigger, a radio-mast modem icon, red/green data arrows lit by DMRD traffic;
  System Status shows "No modem". Modem init now warns when the modem doesn't answer at all
  (previously logged as "modem is responding").
- TFT battery: LiPo discharge curve, 16-sample ADC average, USB hysteresis and a fixed-width slot
  so the icon stops flipping/jumping; battery shown on System Info and published over MQTT
  (`battery_low` at 10%, once a minute).
- TFT boot screen shows a custom boot logo (`/bootlogo.bin`); TFT colour boot logos added
  (`tools/make_tft_logo.py`, 320x170 RLE RGB565) with a monitor icon in the LittleFS browser to
  pick a colour logo. TFT boards given the same partition layout as the commercial TFT board.
- NVS: settings writes are now checked, with a red bar on save failure and NVS usage shown on
  System Info - the first version of the "NVS might be full" visibility that found the real bug on
  2026-12-08.
- Hardware/Network pages on TFT boards: board pins shown read-only, no OLED/SD/Ethernet cards that
  don't apply to that hardware.
- Country guessed from the callsign prefix when the DMR lookup has none (feeds the world map dot,
  flags and history). Online update availability checked per board.
- Fixed a slow "Last 15 Calls" load on the TFT home page; DMR now detects a dead BrandMeister
  connection and reconnects, and no longer raises a false "connection lost" while packets are
  still arriving. ESP-NOW receiver code moved into `receivers/`. Home page now explains why the
  call list couldn't load instead of failing silently.

## 2026-12-04

- **DMR Talker Alias and POCSAG encoding rewritten from the ETSI/ITU standards themselves**,
  replacing the MMDVMHost-derived implementation - clears the GPLv2 lineage for those two pieces
  so the project's own non-commercial terms can apply to them without conflict.
- **Project restructured for PlatformIO**: all source code moved into `src/` with root-relative
  includes (no functional change), and PlatformIO build added (pioarduino 3.3.8, pinned libraries,
  `eth-elite` environment) alongside the existing arduino-cli setup. Board profiles introduced the
  same day, ETH-Elite first (no functional change) - the base the whole board-profile system and
  every board added since was built on.
- **The TFT call screen's first version**: a sample call screen with a Natural Earth world map
  landed in a T-Display-S3 test sketch, then the same day became real - the LilyGO T-Display-S3
  board profile and TFT display task (status + system screens, buttons, backlight), the call
  screen itself (world map, last-heard main screen, TX/IDLE/OFFLINE badge, manual screen-mode
  cycling), a live TFT view on the web home page, the caller's country flag next to talkgroup/slot
  (flag-icons, MIT), and a DMR group-call flag bug fixed along the way. The direct ancestor of the
  web Live View page built on 2026-12-09.
- DMR call and POCSAG activity data moved out of the OLED module into `system_activity` (thread
  -safe, one copy shared by whichever display and the web server need it; adds talkgroup/slot/
  state) - the module the 2026-12-09 Live View's JSON is built on.
- `HARDWARE.md` added (reference hardware, 1.9" TFT pinouts, verified against LilyGO's official
  T-Display-S3 repo); a standalone T-Display-S3 screen test sketch added alongside it.
- Fixed low heap: the Firmware page's GitHub check moved onto the web loop, the log buffer moved to
  PSRAM, smaller task stacks, an optional `HEAP_DEBUG` build flag.
- Fixed bootlogo install failing with HTTP -1: download moved onto the web loop, extraction into a
  small task, decompressor state in PSRAM - the same PSRAM-for-mbedTLS-buffers fix also resolved
  OTA update and the firmware-check HTTP -1 while DMR was running.
- DMR RF: Hamming(15,11)/(13,9) correction of the BPTC matrix before the RS(12,9) check; the RF
  power field on the DMR page now accepts the full 0-255 range (100-254 were wrongly rejected
  before).
- Added "CW ID at startup" (off by default, only with a real callsign) and "Modem debug log" (raw
  modem control commands and NAKs, off by default) settings. Added RX/TX frequency correction (Hz)
  in Modem Settings, applied to every modem frequency command including POCSAG.
- README: commercial-use and licensing clarified across several passes (why hardware vendors are
  listed, that none are licensed to sell devices, a note to device manufacturers). Old `todo.txt`
  removed, the private `todo.md` planning file gitignored instead.

## 2026-12-03

- **The existing non-commercial, amateur-radio-only terms made explicit and visible everywhere**
  (not a change in terms): formal `LICENSE` added (Copyright (c) 2025-2026 PD2EMC and PD8JO)
  stating plainly what had always been the policy - free for licensed radio amateurs, no
  commercial use/sale/hardware without the authors' written consent. `THIRD_PARTY_NOTICES.md`
  added (MMDVM_HS firmware GPLv2, WireGuard BSD-3, UniversalMesh Apache-2.0, crypto/build
  libraries); copyright header added to every source file so none of it reads as unowned/public
  domain.

---

*This file starts from 2026-12-03, when the project was restructured and its existing
non-commercial terms made explicit project-wide. The project's first life before that
(2025-11-24 to 2026-04-02, then an 8-month dormant stretch) is in
[`CHANGELOG-HISTORY.md`](CHANGELOG-HISTORY.md).*
