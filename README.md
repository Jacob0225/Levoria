# Levoria

> A modern Minecraft launcher focused on performance, customization, and giving users complete control over their experience.

## Levoria 2.0

The C++/Qt Levoria 2.0 source is available in the [`Levoria 2.0`](./Levoria%202.0) folder. It keeps Prism Launcher's launcher core while providing Levoria's redesigned library, embedded Discover, Screenshots, Sync, Friends, themes, and official Horizon integration.

# About

**Levoria** is a Minecraft launcher built upon the work of **Revoria**, which itself originated as a fork of **AstralRinth**. Which adds a QoL features!
(It actually works on linux)

---

# Why Levoria

Levoria is designed for users who want:

* A clean and modern interface.
* Greater control over launcher behavior and game instances.
* Support for multiple content providers.
* Powerful instance management tools.
* Built-in crash log analysis.
* Offline account support.
* Cross-platform compatibility.
* A launcher without unnecessary clutter.

---

# Core Features

* Modern, redesigned launcher interface.
* Advanced instance management.
* Memory and Java configuration tools.
* Support for Modrinth content.
* CurseForge content support.
* Built-in AI crash log analysis.
* Screenshot management.
* Shared file synchronization between instances.
* Discord Rich Presence integration.
* Cross-platform support for Windows, and Linux.

---

# File Synchronization

Levoria includes optional file synchronization, allowing multiple instances to share the same files or folders.

This is useful for sharing:

* Resource packs
* Shader packs
* Configuration files
* Saves (when appropriate)
* Other commonly reused files

By sharing files instead of duplicating them, updates only need to be made once while reducing unnecessary disk usage.

---

# Screenshots

## Main Interface

![Levoria Main UI](readme/assets/main-ui.png)

## Content Browser

![Content Browser](readme/assets/discover-content.png)

---

# Installation

Download the latest release from the project's Releases page for your operating system and follow the installer instructions.

Supported platforms:

* Windows (.msi / .exe)
* Linux (.deb / .Appimage)

---

# Getting Started

1. Launch Levoria.
2. Sign in with a Microsoft account or use Offline Mode.
3. Create or import a Minecraft instance.
4. Install mods, resource packs, and shader packs from supported providers.
5. Configure optional shared folders if desired.
6. Launch and play.

---

# AI Crash Analysis

Levoria can analyze Minecraft crash logs using Ollama-compatible APIs.

To configure it:

1. Create an API key through your Ollama-compatible provider.
2. Open **Settings → Crash Analysis**.
3. Paste your API key.
4. Save your settings.

---

# Project Links

* GitHub: *https://github.com/Jacob0225/Levoria*
* Releases: *https://github.com/Jacob0225/Levoria/releases*
* Issue Tracker: *https://github.com/Jacob0225/Levoria/issues*

---

# Credits

Levoria builds upon years of community work.

Project lineage:

* **Levoria**

  * based on **Revoria**

    * based on **AstralRinth**

      * built upon the Theseus / Modrinth launcher ecosystem

We thank the developers and contributors of each project whose work made Levoria possible.

---

# Disclaimer

* Levoria is an independent community project.
* Levoria is not affiliated with or endorsed by Modrinth, AstralRinth, Mojang Studios, or Microsoft.
* Minecraft is a trademark of Mojang Studios.
* Third-party services, APIs, and content providers remain the property of their respective owners.

This was ported fully by a LLM to Electron so it could run on Linux I did little to no coding
