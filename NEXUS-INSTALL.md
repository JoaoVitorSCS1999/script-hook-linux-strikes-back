## Installation

1. Close the game and install the original **Script Hook**. If you want Character Customization 1.0.1 or JetPack 1.2.1, install them now. Undo any previous Linux patch first.
2. In Steam, right-click the game and choose **Manage → Browse local files**. Move the original `dinput8.dll` outside the game folder for safekeeping.
3. Open **linux-strikes-back-drop.zip**. Drag **dinput8.dll** and **scripts** next to the game's executable. Merge the scripts folder and keep its other files.
4. Open **Properties → General → Launch Options** in Steam and enter

   `WINEDLLOVERRIDES="dinput8=n,b" %command%`

5. Launch in Borderless or Windowed mode. After loading, press **F4** for Character Customization or **F3** for JetPack if installed.

No terminal, Python or Binutils required. The loader patches supported files on first launch. Keep the `.lsb-original` backups for uninstalling. See **INSTALL.txt** for rollback instructions and **Linux-Strikes-Back.log** for startup errors.

**Compatibility** — Steam on Linux with Proton, game build 11152800. The drag-and-drop loader has passed Wine startup tests. In-game Proton testing is pending. Entering the character creator can still cause a crash.
