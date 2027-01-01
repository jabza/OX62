# The Browser's engine has moved

WPE WebKit for 32-bit ARM now has a repository of its own, so that other projects can use it and work on it too:

**[github.com/jabza/webkit-wpe-arm32](https://github.com/jabza/webkit-wpe-arm32)**

What was here is there, as ordinary commits: the 43 patches for JavaScript and WebAssembly, the 11 for the browser around it, the tests, and why 32-bit broke in March 2026.

OX62's image will fetch a fixed version from there. What belongs to OX62 alone stays here: the Browser app, its settings, its lockdown, and [drawing](drawing), the study of how WPE paints on the radio's Mali-400.
