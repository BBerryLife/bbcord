# BBCordHeadless

BBCord's background service for BlackBerry 10.

- **Notifications while the app is closed.** When the BBCord UI is not running, the service logs
  in with the saved Discord token, keeps the gateway connected and turns new DMs/mentions into
  BlackBerry Hub items. It runs the same client code as the app (compiled from the BBCord
  sources in `../src`), so behaviour is identical.
- **Handoff with the UI.** Only one of them holds the gateway connection: while the UI is open
  the service disconnects, when the UI closes the service reconnects (UI pid file
  `bbcord_ui.pid` + `UI_OPENED`/`UI_CLOSED` invokes, see `../src/core/ServiceHandoff.hpp`).
- **Hub actions without opening the app.** It is the Hub account's invoke target: *Mark Read*,
  *Mark Unread* and *Delete* are handled here in the background, a tap on an item is forwarded
  to the UI.

It does nothing without a saved login: log in once in the BBCord app. If Discord rejects the
saved token the service stays idle until the app has run again.

Log file: `bbcord_service.log` in the app's data folder.

## Layout

The service lives in `headless/` inside the BBCord repo (merged from the former standalone
BBCordHeadless repo):

```
bbcord/              (the app)
bbcord/headless/     (this project)
```

`BBCordHeadless.pro` compiles the BBCord core from `../src` and `../third_party`.
`../bar-descriptor.xml` packages `headless/arm/BBCordHeadless` (device) and
`headless/x86/BBCordHeadless` (simulator). The top-level `Makefile` builds this project
automatically before packaging the app, so a normal BBCord build is enough.

## Notes

- Avatars are not downloaded and the bootstrap caches are not written in the service.
- Mentions in server channels depend on what Discord sends to a session that has not opened
  those channels; DMs are always delivered.
