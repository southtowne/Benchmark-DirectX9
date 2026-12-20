# Andrew D3D9 Human Benchmark
Measure your reaction time at a high framerate.

![GitHub Release Downloads](https://img.shields.io/github/downloads/southtowne/Benchmark-DirectX9/total)

# Usage
Simply follow the quick and easy steps below ↓

1. Download [Andrew_D3D9HumanBench](https://github.com/southtowne/Benchmark-DirectX9/releases/download/v2/Andrew_D3D9HumanBench.exe).
2. Run as admin
3. Click the black & it will turn red, then green. React as fast as you can without predicting. Press escape whenever you're ready to finish.

# Optional: Build instructions
**Prerequisites:** Windows 10/11 x64, [Git](https://git-scm.com/downloads), Visual Studio 2019 or newer with the "Desktop development with C++" workload (MSVC toolset, Windows 10/11 SDK). If Visual Studio isn't installed, `build.cmd` downloads the Zig compiler (78 MB) and uses that instead.

**Build:** open a Command Prompt and run:

```
git clone https://github.com/southtowne/Benchmark-DirectX9
cd Benchmark-DirectX9
build.cmd
```

**Output:** the exe lands at `x64\Release\andrew_d3d9HumanBench.exe`

Right-click `andrew_d3d9HumanBench.exe` -> Run as administrator.
