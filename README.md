# Spotify Miniplayer (ESP32 CYD)

A portable, rechargeable music controller built on an ESP32-2432S028R ("Cheap Yellow Display"). It shows what's playing on Spotify, with album art, track and artist, and a live progress bar, and lets you skip back, play/pause and skip forward by touch.

## Features
- Live track, artist and album art from the Spotify Web API (polled every 3 s)
- Smooth progress bar updated locally between polls
- Touch zones: left = previous, center = play/pause, right = next
- Wi-Fi setup through a captive-portal hotspot (WiFiManager), no hardcoded passwords
- Refreshes the Spotify access token automatically, 1 minute before it expires

## How it works
- `spotify_miniplayer.ino`: ESP32 firmware (Arduino C++). The display (TFT_eSPI) and the XPT2046 touch controller run on separate SPI buses. Album art JPEGs are downloaded into a buffer and decoded on-device with TJpg_Decoder.
- `get_refresh_token.py`: one-time Python script that runs Spotify's OAuth login flow locally and prints a refresh token for the firmware.

## Setup
1. Create a Spotify developer app and run `get_refresh_token.py` with your client ID and secret
2. Paste the client ID, secret and refresh token into the firmware (never commit them)
3. Flash with the Arduino IDE (ESP32 board package); on first boot, join the "SpotifyMiniPlayer" hotspot to set up Wi-Fi
