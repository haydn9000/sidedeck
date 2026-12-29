# Security

Please don't open a public issue for a security problem. Use **Security > Report a vulnerability** on this
repository's GitHub page, which only the maintainer can see. Include the version or commit and the steps to
reproduce it.

Fixes go into the latest version on `main`. Older versions are not updated.

## How the device protects itself
- The setup page is closed until someone opens it on the device. It closes by itself after 10 minutes without use.
- Opening it on your own Wi-Fi needs the code on the screen. Five wrong codes close it. The device's own setup Wi-Fi
  uses that code as its password.
- Certificates are checked on every `https` connection.

Known limits:
- The setup page uses plain `http`, so others on the same network could read what you send. Use a network you trust.
- Settings, the Wi-Fi password and the Home Assistant token are stored unencrypted. Someone holding the device can read them.
- The `dev` build can be controlled over USB. Use the normal build for everyday use.
