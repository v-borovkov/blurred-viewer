# Blurred Viewer

> **Note:** Blurred Viewer is currently in **alpha**. While core features and automated tests are in place, please report any compositor-specific quirks or edge cases via GitHub Issues.

A lightweight, translucent Wayland image viewer written in pure C and GTK4 with Cairo superellipse glass framing, smooth zoom/pan, and live Blurred Suite theme synchronization.

## Build & Install

```bash
make -j"\$(nproc)"
sudo make install
```
