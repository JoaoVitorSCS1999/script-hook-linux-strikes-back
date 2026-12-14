## All-in-one installation

Download **linux-strikes-back-all-in-one.zip**. It includes Script Hook, Character Customization 1.0.1, JetPack 1.2.1, controller support and 13 character presets. No other mod downloads or terminal commands are needed.

1. Close the game. In Steam select **Manage → Browse local files**. Back up existing mod files and the scripts folder outside the game directory.
2. Extract the ZIP beside the game executable. Merge the scripts folder. Replace old mod DLLs, but keep your character saves, CustomizerData.dat and settings when upgrading.
3. In Steam, open **Properties → General → Launch Options** and enter

   `WINEDLLOVERRIDES="dinput8=n,b" %command%`

4. Launch in borderless or windowed mode. After loading, press **F2** or **View + D-pad Up**. Choose **1 / Y** for characters or **2 / X** for JetPack. **F4** and **F3** still open the individual menus.

For Steam on Linux with Proton, game build 11152800. Live gameplay testing of this combined build is pending. Avoid opening menus during loading. Entering the character creator may crash the game.

Original Script Hook by LestatRhodes. Character Customization and JetPack by jedijosh920. This is an unofficial Linux adaptation.
