# main: device composition root

Starts NVS and Recovery, logs the board revision, opens the UI bundle and display,
starts GSP, then wires `app_scanner` into `app_wardrobe`. No UI or scan logic
lives here. A bundle or display failure returns early with Recovery reachable.
Everything created here lives until reboot.
