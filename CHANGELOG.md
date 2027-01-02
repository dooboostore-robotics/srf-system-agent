# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project adheres to
[Semantic Versioning](https://semver.org/spec/v2.0.0.html). No version has been released yet.

## [Unreleased]

### Changed

- The texts of the viewer plugins are in `configs/lang/` (were in `artifacts/lang/`). A plugin gives the folder to the viewer (`add_lang` of srf-viz), so they are read at start and not built in.
- The web plugin is classes, one file each (`viz/web/front/`: `ResourcesPlugin.ts`, `Resources.ts`, `terminal/`), and `index.ts` exports `PluginDefinition`s (needs the srf-viz with them). Names of the elements start with `srf-system-agent-`. The panel says that nothing comes after 3 s (was 4 s), as the other panels of devices do.
- The web plugin is written in TypeScript with SWC (`viz/web/front/*.ts`) and built into one file, `artifacts/viz/web/srf_system_agent.js`, served as `/srf_system_agent.js` (was `/plugins/resources.js`). It looks and works as before, and needs a srf-viz that serves `/swc.js`.
- The texts of the viewer plugins are in `artifacts/lang/`, one file per language, and shown in the language of the viewer (see "Texts in other languages" of srf-engine).

### Added

- Every topic can be switched off and on while the node runs (`enable_diagnostics`, `enable_system_terminal_out`, …; see srf-engine).
- Qt viewer: a "명령 · 터미널" (commands · terminal) dock with saved command buttons, like the web viewer.

### Security

- An App on a network with `network.security: false` (also when it listens only on `127.0.0.1`) offers no shell: `system/command` and `system/terminal/*` are not created. The log and the viewers say why and how to turn it on.
- Terminal input and output go only between the robot and the App that opened the terminal. The `system/terminal/open` reply has a new field `app`; publish `system/terminal/in` to that App.
- `system/command` logs the length and exit code of a command, not its text.
- Shells do not inherit environment variables whose name contains `TOKEN`, `KEY`, `PASSWORD` or `SECRET`.
- "Restart engine" (web, Qt) no longer shows the engine's command line. The restarted engine gets its own environment back, secrets included; needs `bash` on the robot.
- The web and Qt viewers warn not to put passwords in saved command buttons.

### Fixed

- Web panel, several robots: with a terminal open on one robot and the reference on another, "Restart the engine" went to the reference while Reboot and Power off went to the robot of the terminal. Every command now goes to one App: the one with the open terminal, else the reference. The question before a command names it, and "Close terminal" names the robot when it is not the reference.
- Qt terminal panel, several robots: the same rule and the same texts. Also when the reference changes while the question is on the screen or the terminal is being opened, the command goes to the App that the question names.
- Web panel: the question before a restart, reboot or power off, the line under the graph and the answer of "Restart the engine" showed `<span lang=…>` and both languages; "cannot open" and "shell ended" stayed empty in the terminal.
- Qt terminal panel: with several robots, terminal and command calls go to the robot on screen instead of the nearest one.
- "Restart engine" no longer waits for an engine that has already ended but was not collected by its parent (a zombie).
