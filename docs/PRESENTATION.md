# PawPal presentation

Use the paired Telegram account in a private chat with the bot. The main
ESP32 needs Wi-Fi. Leave the laptop Telegram monitor off while the board
is polling. The camera uses the existing P5 protocol and two matching
predictions at 75% or higher. The camera firmware stays unchanged.

1. Place the bowl, check the flap and wake the servo power bank.
2. Send `/demo_on`. This starts a 15-minute session disarmed.
3. Check `/status`. Clear the sensor beyond 35 cm for at least a second.
4. Send `/arm` and wait for confirmation. Keep hands and pets away.
5. Present a cat photo within 30 cm of the sensor. Hold steady for up to
   12 seconds. Green blinks during scanning and stays on during a feed.
   Two red flashes indicate dog or unknown. Solid red means check `/faults`.
6. Check the actual flap and bowl. The counter records requests and cannot
   confirm delivery. Move away for at least one second between demonstrations.
   Allow 15 seconds between feeds. `/feed_cat` requests a manual cycle
   while armed, without camera classification.
7. Send `/disarm` to stop feeding or `/demo_off` to disarm and return to
   normal mode. Expiry also disarms. Normal mode preserves the 30-minute
   cooldown from the last feed. A reboot starts disarmed outside demo mode.

Other commands include `/help`, `/water`, `/history`, `/calibration`,
`/selftest` (disarmed demo, LEDs and buzzer output only) and `/refill_cat`
(resets the estimate to ten after a physical refill). If the gate stalls,
disconnect servo power immediately. Telegram commands depend on connectivity.
