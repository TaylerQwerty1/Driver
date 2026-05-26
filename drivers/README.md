# KMDF driver skeletons — variants 2..5

Each folder contains a complete, **single-file** KMDF driver project for one
lab variant. Built and laid out for maximum simplicity: one source file, one
INF, one project, one `build.bat`.

| Folder              | Variant | Device                       | Output `.sys`            |
| ------------------- | ------- | ---------------------------- | ------------------------ |
| `2_EthernetDriver`  | 2       | Ethernet network adapter     | `EthernetDriver.sys`     |
| `3_VideoDriver`     | 3       | Graphics / video card        | `VideoDriver.sys`        |
| `4_TempSensorDriver`| 4       | Temperature sensor           | `TempSensorDriver.sys`   |
| `5_PrinterDriver`   | 5       | Printer                      | `PrinterDriver.sys`      |

## One-time prerequisites (on Windows)

1. Install **Visual Studio 2022** (Community is fine) — include the workload
   **"Desktop development with C++"**.
2. Install the matching **Windows 11 SDK** (Visual Studio installs the
   current one automatically).
3. Install the **Windows Driver Kit (WDK)** — get it from Microsoft and let it
   install the matching Visual Studio extension at the end.

That's it. No other setup.

## How to build (the simple way)

- Open the variant folder.
- **Double-click `build.bat`**.

The script:
1. Locates MSBuild via `vswhere.exe` (no need to open any "Developer Command Prompt").
2. Builds `*.sln` for `Debug|x64`.
3. Prints the path to the produced `.sys` file.

To build **all four variants at once**, double-click `build_all.bat` in this
folder.

## How to build from the IDE (alternative)

Open the `.sln` file in Visual Studio 2022 → menu **Build → Build Solution**
(or press `Ctrl+Shift+B`).

## Output

After a successful build you get, inside each variant folder:

```
x64\Debug\<Name>\<Name>.sys
x64\Debug\<Name>\<Name>.inf
x64\Debug\<Name>\<Name>.cat   (auto-generated, unsigned)
```

## Installing on a test machine (optional)

1. Enable **test signing** on the target VM/PC (run as Administrator):
   ```
   bcdedit /set testsigning on
   ```
   Reboot.
2. Copy the entire `x64\Debug\<Name>\` directory to the test machine.
3. From an admin command prompt in that folder:
   ```
   pnputil /add-driver <Name>.inf /install
   ```
   Or use **Device Manager → Add legacy hardware → Have Disk…** and point at the `.inf`.

To remove:
```
pnputil /delete-driver <Name>.inf /uninstall /force
```

## Notes

- All four drivers are intentionally minimal KMDF demos suitable for the lab.
  Production-grade Ethernet drivers normally use **NDIS**, video drivers use
  **WDDM/DXGK**, and printer drivers use the **v3/v4 printer subsystem**.
  These skeletons demonstrate the core lifecycle (`DriverEntry`,
  `EvtDeviceAdd`, I/O queues, IOCTLs) using only the public KMDF surface so
  the build works out of the box from a freshly installed WDK.
- Driver names, INF class GUIDs, device interface GUIDs and IOCTL codes are
  unique per variant.
