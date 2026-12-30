# Audire

*Audire*: "to hear" in Latin. A plugin by gxs.

Audire streams your DAW's audio in real time. The other person opens a link in the browser and listens, with nothing to install and no account to create. Move a fader and they hear it.

## Install

1. Download the latest version from [Releases](https://github.com/gxs-dsp/audire/releases) and unzip it.
2. Copy the plugin to your plugin folder:
   - **Windows:** the whole `Audire.vst3` folder to `C:\Program Files\Common Files\VST3`
   - **Mac:** `Audire.vst3` to `/Library/Audio/Plug-Ins/VST3`. For Logic, `Audire.component` to `/Library/Audio/Plug-Ins/Components`
3. Rescan plugins in your DAW.

**If macOS blocks the plugin**, open Terminal and run:
`sudo xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/Audire.vst3`

## Share your mix

The plugin's interface is in Portuguese. The labels you need are in bold.

1. Put Audire last on the master channel. If you use room or headphone correction, place Audire before it.
2. The first time, paste the server address into the **Link** card and click **Salvar** (Save).
3. Type the track name and your name at the top. Your listener sees both.
4. Turn on **Compartilhar** (Share), click **Copiar** (Copy) and send the link.
5. Your listener opens the link and clicks **Ouvir** (Listen).

## Good to know

- **Send level:** the **Envio** knob changes only what listeners hear, never your mix. Double-click it to go back to 0 dB.
- **Quality:** 128 to 510 kbps. 256 is a good default. The audio is compressed, so send a WAV to approve a master.
- **Listeners:** up to 8 at once. Each one uses your upload bandwidth.
- **Your link:** it stays the same between sessions. Anyone who has it can listen while you are live. To replace it, click the gxs logo and then **Novo link** (New link).
- **Use one copy of the plugin at a time.**

## If something goes wrong

- **The listener can't connect:** some networks, especially mobile data, block direct connections. Try another network.
- **The sound cuts out:** the listener can set **Atraso** (Delay) to **estável** (stable).
- **The page says "fora do ar" (off air):** check that sharing is turned on in the plugin.

## Privacy

Audio goes straight from your computer to the listener. The server only introduces the two sides, and it sees the track name and your name. As in any direct connection, you and your listener may be able to see each other's IP address.

## License

Free and open source under the [AGPL-3.0](LICENSE).
