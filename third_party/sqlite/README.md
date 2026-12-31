# SQLite Dependency Notice

No SQLite amalgamation source files are bundled inside this package because this build environment does not have outbound internet access to retrieve the official SQLite amalgamation from sqlite.org.

## Official Installation (Recommended on Windows)
Using MSYS2 UCRT64 shell:
```bash
pacman -Syu
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-sqlite3 mingw-w64-ucrt-x86_64-binutils
```

## Alternative: Official Amalgamation
If you prefer compiling SQLite directly into the binary:
1. Download the official amalgamation archive from https://www.sqlite.org/download.html
2. Extract `sqlite3.c` and `sqlite3.h` into this directory (`third_party/sqlite/`).
3. `BUILD.bat` automatically detects `third_party\sqlite\sqlite3.c` and compiles it when present; otherwise it links against `-lsqlite3` from MSYS2 UCRT64.

SQLite is in the public domain: https://www.sqlite.org/copyright.html
