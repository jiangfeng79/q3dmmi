## Welcome to q3dmmi
![Demo](https://github.com/jiangfeng79/q3dmmi/blob/master/hmiios2014/Screenshots/4.png)
![Demo](https://github.com/jiangfeng79/q3dmmi/blob/master/hmiios2014/Screenshots/Screenshot_20260822_122455.png)

This is a hobby project I started from 2007.
The purpose is to use modern widget lib with opengl support to draw hardware accel. vector graphics(maps).
[Wiki](https://github.com/jiangfeng79/q3dmmi/wiki).

Binary Builds:
[AppVeyor](https://ci.appveyor.com/project/jiangfeng79/q3dmmi/build/artifacts)

## History
- Due to work requirement, 2D vector graphics engine was explored. Linux/Xlib/motif was the platform used.
- Initial attemp of using gtk/gtkglext was performed. Later it turned to be a demo project for the employer and became propriete.
- QT drew my attention on 2013 but it had poor support for opengl by the time. With the release of QT5, the time became ripe, an initial version was release in 2014.
- Hence the project halted.

## Howto
Check [wiki](https://github.com/jiangfeng79/q3dmmi/wiki) for building guide

Flight trails fade from the oldest recorded position toward the aircraft.

### Uncapped rendering performance

With Vsync disabled, Qt's window-update scheduling can limit render FPS. To
reduce the update idle time, set `QT_QPA_UPDATE_IDLE_TIME` to `0` before
launching HMIIOS from the same shell:

PowerShell:

```powershell
$env:QT_QPA_UPDATE_IDLE_TIME = "0"
```

POSIX shell:

```sh
export QT_QPA_UPDATE_IDLE_TIME=0
```

This opt-in setting affects Qt window updates in both Vsync modes, may increase
CPU usage or reduce input responsiveness, and depends on the platform backend.
Restart the application after changing it. The default remains unchanged.

I wish the project could help people who are doing GIS systems and demands fluent performance with PC hardware. 
