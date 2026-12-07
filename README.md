# 🦅 [RAPTR]: Remote Controlled Raptor Feeder

> "A remote-controlled feeder that allows you to dispense up to 8 mice, from a distance of 100+ feet."

<!-- PHOTO: Hero shot. Finished project, ideally in use. -->
<img width="480" height="598" alt="image" src="https://github.com/user-attachments/assets/6bebf957-e9bc-4bdf-ae94-0f3524422e9d" />

---

## 📖 Table of Contents

- [About](#-about)
- [Features](#-features)
- [Demo](#-demo)
- [Bill of Materials](#-bill-of-materials)
- [Where to Buy Parts](#-where-to-buy-parts)
- [Tools Required](#-tools-required)
- [Build Instructions](#-build-instructions)
- [Wiring](#-wiring)
- [Software and Firmware](#-software-and-firmware)
- [Usage](#-usage)
- [Safety and Animal Welfare](#-safety-and-animal-welfare)
- [Troubleshooting](#-troubleshooting)
- [Roadmap](#-roadmap)
- [Contributing](#-contributing)
- [License](#-license)
- [Acknowledgments](#-acknowledgments)

---

## 🧭 About

This project was originally created by the Multidisciplinary Design Program Leslie Science and Nature Center student research team at the University of Michigan.

The purpose of this project is to provide all the tools and resources to create your own remote controlled raptor feeder than can be used for school demonstrations or as a stand in feeder that stays in the enclosure. There is also the ability to connect 4 different dispensers with a single remote, allowing a trainer to have a raptor travel from one dispenser to another, expanding the demonstration experience. This also frees up other nature center staff to go to other demonstrations or to maintain the nature center. 

Rehabbers, wildlife researchers, and nature center employees can take advantage of this machine.

**Project status:** `Beta`

---

## ✨ Features

- Remote-controlled dispensing over 1000 ft in line of sight usage
- Rated for IP insert weather proofing
- Battery life of 200+ hours
- 8 sections for raptor food
- Up to 4 different dispensers per remote

---

## 🎬 Demo

<!-- PHOTO/GIF: Feeder in action -->


<!-- VIDEO: Link to a YouTube/Vimeo demo if you have one -->
[▶️ Watch the full demo video]((https://drive.google.com/file/d/1ei4SLmIFXD38bDjMROuv0fFyxVU0Frxk/view?usp=sharing))

---

## 🧾 Bill of Materials

| # | Part | Qty | Approx. Cost | Notes |
|---|------|-----|--------------|-------|
| 1 | [Microcontroller] | 1 | $[0.00] | [Notes] |
| 2 | [Servo / motor] | 1 | $[0.00] | [Notes] |
| 3 | [Remote / receiver] | 1 | $[0.00] | [Notes] |
| 4 | [Battery] | 1 | $[0.00] | [Notes] |
| 5 | [Enclosure / housing] | 1 | $[0.00] | [Notes] |
| 6 | [Food tray / hopper] | 1 | $[0.00] | [Notes] |
| 7 | [Fasteners, wire, etc.] | - | $[0.00] | [Notes] |

**Estimated total cost:** `$[TOTAL]`

---

## 🛒 Where to Buy Parts

| Part | Supplier | Link |
|------|----------|------|
| [Microcontroller] | [Adafruit / SparkFun / Amazon] | [Link] |
| [Servo / motor] | [Supplier] | [Link] |
| [Remote / receiver] | [Supplier] | [Link] |
| [Battery] | [Supplier] | [Link] |
| [Enclosure materials] | [Supplier] | [Link] |
| [Hardware / fasteners] | [Supplier] | [Link] |

**3D printed parts:** STL files are in [`/hardware/stl`](hardware/stl). [Print settings: material, layer height, infill, supports.]

> 💡 *Tip: This cost includes every possible part that can be added to the system. In many cases, every part isn't necessarily needed, such as heaters and temperature sensors, or even a battery if the goal is an in place feeder*

---

## 🧰 Tools Required

- [Soldering iron]
- [3D printer (optional)]
- [Screwdrivers / hex keys]
- [Wire strippers]
- [Other]

---

## 🔨 Build Instructions

### Step 1: [Prepare the housing]
[Instructions.]

<!-- PHOTO: Step 1 -->
![Step 1](images/step-01.jpg)

### Step 2: [Install the dispensing mechanism]
[Instructions.]

<!-- PHOTO: Step 2 -->
![Step 2](images/step-02.jpg)

### Step 3: [Wire the electronics]
[Instructions.]

<!-- PHOTO: Step 3 -->
![Step 3](images/step-03.jpg)

### Step 4: [Assemble and test]
[Instructions.]

<!-- PHOTO: Step 4 -->
![Step 4](images/step-04.jpg)

*(Add or remove steps as needed.)*

---

## 🔌 Wiring

<!-- PHOTO/DIAGRAM: Wiring diagram or schematic -->
![Wiring diagram](images/wiring-diagram.png)

| Component | Pin / Connection |
|-----------|------------------|
| [Servo signal] | [Pin X] |
| [Receiver] | [Pin X] |
| [Power] | [Pin X] |

---

## 💻 Software and Firmware

### Requirements
- [Arduino IDE / PlatformIO / Python version]
- [Libraries]

### Installation

```bash
# Clone the repository
git clone https://github.com/[YOUR-USERNAME]/[REPO-NAME].git
cd [REPO-NAME]

# [Any install or build commands]
```

### Flashing the Firmware
1. [Connect the board via USB]
2. [Open `firmware/[FILE]`]
3. [Select board and port]
4. [Upload]

### Configuration

```cpp
// Example config values
#define [SETTING_1] [VALUE]
#define [SETTING_2] [VALUE]
```

---

## 🎮 Usage

1. [Power on the feeder.]
2. [Pair or connect the remote.]
3. [Load food into the
