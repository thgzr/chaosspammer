# ChaosSpammer

ChaosSpammer is a utility for the ARPG game *Path of Exile 2*.  
Its goal is to automate the process of repeatedly using Chaos Orbs on an item.

A Chaos Orb rerolls the item’s properties randomly, and there are thousands of possible outcomes.  
We are interested only in a small subset of them. ChaosSpammer automates this otherwise tedious process.

---

## How it works

1. Set up Chaos Orb coordinates.
2. Set up item coordinates.
3. Set up the scan zone (the area where item properties are displayed).
4. Set up the property to look for.
5. Launch the scanner.

The program performs one Chaos Orb use, then captures the screen and analyzes the image using the **Tesseract OCR engine**.

- If the desired property is found → the program stops.
- If not → the process repeats.

---

## Requirements

- Windows 10/11
- Visual Studio 2022 (with C++ workload)
- CMake
- Ninja
- vcpkg

---

## Setup

```powershell
git clone https://github.com/thgzr/chaosspammer.git
cd chaosspammer

git clone https://github.com/microsoft/vcpkg C:\Users\<user>\vcpkg
C:\Users\<user>\vcpkg\bootstrap-vcpkg.bat
setx VCPKG_ROOT "C:\Users\<user>\vcpkg"

Restart your terminal or VS after setting VCPKG_ROOT

Build.
In visual studio open project folder
Select preset: x64-debug
Configure
Build

Run
out/build/x64-debug/chaosspammer.exe