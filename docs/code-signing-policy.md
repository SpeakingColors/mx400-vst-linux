# Code signing

The MX400 Controller installers are **not code signed**. We do not pay for certificates and we are not using a free signing service for now.

What you will see:
- **Windows:** SmartScreen may show "Windows protected your PC". Click More info, then Run anyway.
- **macOS:** a warning the first time you open the installer. See [macos-install.md](macos-install.md).
- **Linux:** no such step.

## Windows without the warning
Your browser marks downloads as "from the internet", and Windows warns about marked files. Either:
- right click the downloaded zip, choose Properties, tick **Unblock**, click OK, and only then extract it, or
- download it in Terminal instead of the browser, which adds no mark: `curl.exe -L -o "$HOME\Downloads\MX400Controller.zip" https://github.com/SpeakingColors/mx400-vst-linux/releases/download/v0.2.0/MX400Controller-v0.2.0.zip`

Only do this for files from the official release page.

## How to check a download yourself
- The full source code is public and the installers are built by public GitHub Actions from it.
- Every release has `SHA256SUMS` inside the zip. Check your files against it (`sha256sum -c SHA256SUMS` on Linux, `shasum -a 256 -c SHA256SUMS` on macOS).
