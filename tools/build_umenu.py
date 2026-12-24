#!/usr/bin/env python3
"""Rebuild app/src/main/assets/ut99_patches/System/UMenu.u with the Shield menu changes.

Needs a Windows UT99 install (for UCC.exe). No script source is stored in the repo:
it is exported from upstream's UMenu.u, edited here, and compiled again.

    python tools/build_umenu.py --install "Windows UT99 Install/Unreal Tournament GOTY" --work ../ut99-ucc
"""
import argparse
import glob
import os
import re
import shutil
import struct
import subprocess
import sys

ASSET = "app/src/main/assets/ut99_patches/System/UMenu.u"
BASE_COMMIT = "ffa52d5"  # upstream: the edits below apply to its UMenu.u
REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def edit(text, anchor, new, after=True, replace=False):
    if text.count(anchor) != 1:
        sys.exit("anchor not found exactly once: %r (%d)" % (anchor, text.count(anchor)))
    if replace:
        return text.replace(anchor, new)
    return text.replace(anchor, anchor + new if after else new + anchor)


def video_window(t):
    t = edit(t, "// Brightness\nvar UWindowHSliderControl BrightnessSlider;", """// Texture Filtering
var UWindowComboControl FilterCombo;
var localized string FilterText;
var localized string FilterHelp;
var localized string FilterModes[6];

// S3TC textures
var UWindowCheckbox S3TCCheck;
var localized string S3TCText;
var localized string S3TCHelp;

""", after=False)
    t = edit(t, "\t// Brightness\n\tBrightnessSlider = ", """\t// Texture Filtering (read by the OpenGL ES driver on FLUSH)
\tFilterCombo = UWindowComboControl(CreateControl(class'UWindowComboControl', CenterPos, ControlOffset, CenterWidth, 1));
\tFilterCombo.SetText(FilterText);
\tFilterCombo.SetHelpText(FilterHelp);
\tFilterCombo.SetFont(F_Normal);
\tFilterCombo.SetEditable(False);
\tFilterCombo.AddItem(FilterModes[0], "1");
\tFilterCombo.AddItem(FilterModes[1], "0");
\tFilterCombo.AddItem(FilterModes[2], "2");
\tFilterCombo.AddItem(FilterModes[3], "4");
\tFilterCombo.AddItem(FilterModes[4], "8");
\tFilterCombo.AddItem(FilterModes[5], "16");
\tControlOffset += 25;

\t// S3TC textures (also applied by the driver on FLUSH)
\tS3TCCheck = UWindowCheckbox(CreateControl(class'UWindowCheckbox', CenterPos, ControlOffset, CenterWidth, 1));
\tS3TCCheck.SetText(S3TCText);
\tS3TCCheck.SetHelpText(S3TCHelp);
\tS3TCCheck.SetFont(F_Normal);
\tS3TCCheck.Align = TA_Left;
\tControlOffset += 25;

""", after=False)
    t = edit(t, "\tBrightness = int(float(", """\tParseString = GetPlayerOwner().ConsoleCommand("get ini:Engine.Engine.GameRenderDevice TextureFiltering");
\tP = FilterCombo.FindItemIndex2(ParseString);
\tif(P < 0)
\t\tP = 1;
\tFilterCombo.SetSelectedIndex(P);
\tS3TCCheck.bChecked = bool(GetPlayerOwner().ConsoleCommand("get ini:Engine.Engine.GameRenderDevice UseS3TC"));
""", after=False)
    t = edit(t, "\tBrightnessSlider.SetSize(CenterWidth, 1);", """\tFilterCombo.SetSize(CenterWidth, 1);
\tFilterCombo.WinLeft = CenterPos;
\tFilterCombo.EditBoxWidth = 100;

\tS3TCCheck.SetSize(CenterWidth-100+16, 1);
\tS3TCCheck.WinLeft = CenterPos;

""", after=False)
    t = edit(t, "\t\tcase BrightnessSlider:\n", """\t\tcase FilterCombo:
\t\t\tFilterChanged();
\t\t\tbreak;
\t\tcase S3TCCheck:
\t\t\tS3TCChanged();
\t\t\tbreak;
""", after=False)
    t = edit(t, "function BrightnessChanged()", """function S3TCChanged()
{
\tif(bInitialized)
\t{
\t\tGetPlayerOwner().ConsoleCommand("set ini:Engine.Engine.GameRenderDevice UseS3TC "$S3TCCheck.bChecked);
\t\tGetPlayerOwner().ConsoleCommand("FLUSH");
\t}
}

function FilterChanged()
{
\tif(bInitialized)
\t{
\t\tGetPlayerOwner().ConsoleCommand("set ini:Engine.Engine.GameRenderDevice TextureFiltering "$FilterCombo.GetValue2());
\t\tGetPlayerOwner().ConsoleCommand("FLUSH");
\t}
}

""", after=False)
    return edit(t, '     BrightnessText="Brightness"\n', '''     S3TCText="S3TC Textures"
     S3TCHelp="Use the high resolution compressed textures where a texture file includes them. Unchecked uses the standard textures."
     FilterText="Texture Filtering"
     FilterHelp="Smoothing of textures. The anisotropic modes keep floors and walls sharp at shallow angles and include trilinear filtering."
     FilterModes(0)="Bilinear"
     FilterModes(1)="Trilinear"
     FilterModes(2)="Anisotropic 2x"
     FilterModes(3)="Anisotropic 4x"
     FilterModes(4)="Anisotropic 8x"
     FilterModes(5)="Anisotropic 16x"
''', after=False)


def audio_window(t):
    """3D sound settings, read by UGenericAudioSubsystem; all apply while playing."""
    t = edit(t, "// Voice Messages\nvar UWindowCheckbox VoiceMessagesCheck;", """// 3D sound
var bool bAudioReady;
var UWindowCheckbox OpenALCheck;
var localized string OpenALText;
var localized string OpenALHelp;
var UWindowComboControl OutputCombo;
var localized string OutputText;
var localized string OutputHelp;
var localized string OutputModes[4];
var UWindowComboControl ReverbCombo;
var localized string ReverbText;
var localized string ReverbHelp;
var localized string ReverbModes[3];
var UWindowHSliderControl ReverbSlider;
var localized string ReverbVolumeText;
var localized string ReverbVolumeHelp;
var UWindowCheckbox MuffleCheck;
var localized string MuffleText;
var localized string MuffleHelp;

""", after=False)
    t = edit(t, """	SoundVolumeSlider.SetFont(F_Normal);
	ControlOffset += 25;
""", """
	OpenALCheck = UWindowCheckbox(CreateControl(class'UWindowCheckbox', CenterPos, ControlOffset, CenterWidth, 1));
	OpenALCheck.bChecked = bool(GetPlayerOwner().ConsoleCommand("get ini:Engine.Engine.AudioDevice UseOpenAL"));
	OpenALCheck.SetText(OpenALText);
	OpenALCheck.SetHelpText(OpenALHelp);
	OpenALCheck.SetFont(F_Normal);
	OpenALCheck.Align = TA_Left;
	ControlOffset += 25;

	OutputCombo = UWindowComboControl(CreateControl(class'UWindowComboControl', CenterPos, ControlOffset, CenterWidth, 1));
	OutputCombo.SetText(OutputText);
	OutputCombo.SetHelpText(OutputHelp);
	OutputCombo.SetFont(F_Normal);
	OutputCombo.SetEditable(False);
	OutputCombo.AddItem(OutputModes[0]);
	OutputCombo.AddItem(OutputModes[1]);
	OutputCombo.AddItem(OutputModes[2]);
	OutputCombo.AddItem(OutputModes[3]);
	OutputCombo.SetSelectedIndex(Clamp(int(GetPlayerOwner().ConsoleCommand("get ini:Engine.Engine.AudioDevice SoundOutput")), 0, 3));
	ControlOffset += 25;

	ReverbCombo = UWindowComboControl(CreateControl(class'UWindowComboControl', CenterPos, ControlOffset, CenterWidth, 1));
	ReverbCombo.SetText(ReverbText);
	ReverbCombo.SetHelpText(ReverbHelp);
	ReverbCombo.SetFont(F_Normal);
	ReverbCombo.SetEditable(False);
	ReverbCombo.AddItem(ReverbModes[0]);
	ReverbCombo.AddItem(ReverbModes[1]);
	ReverbCombo.AddItem(ReverbModes[2]);
	ReverbCombo.SetSelectedIndex(Clamp(int(GetPlayerOwner().ConsoleCommand("get ini:Engine.Engine.AudioDevice ReverbMode")), 0, 2));
	ControlOffset += 25;

	ReverbSlider = UWindowHSliderControl(CreateControl(class'UWindowHSliderControl', CenterPos, ControlOffset, CenterWidth, 1));
	ReverbSlider.SetRange(0, 255, 16);
	ReverbSlider.SetValue(int(GetPlayerOwner().ConsoleCommand("get ini:Engine.Engine.AudioDevice ReverbVolume")));
	ReverbSlider.SetText(ReverbVolumeText);
	ReverbSlider.SetHelpText(ReverbVolumeHelp);
	ReverbSlider.SetFont(F_Normal);
	ControlOffset += 25;

	MuffleCheck = UWindowCheckbox(CreateControl(class'UWindowCheckbox', CenterPos, ControlOffset, CenterWidth, 1));
	MuffleCheck.bChecked = bool(GetPlayerOwner().ConsoleCommand("get ini:Engine.Engine.AudioDevice UseOcclusion"));
	MuffleCheck.SetText(MuffleText);
	MuffleCheck.SetHelpText(MuffleHelp);
	MuffleCheck.SetFont(F_Normal);
	MuffleCheck.Align = TA_Left;
	ControlOffset += 25;

	bAudioReady = True;
""")
    t = edit(t, "\tSoundVolumeSlider.WinLeft = CenterPos;\n", """
	OpenALCheck.SetSize(CenterWidth-90+16, 1);
	OpenALCheck.WinLeft = CenterPos;

	OutputCombo.SetSize(CenterWidth, 1);
	OutputCombo.WinLeft = CenterPos;
	OutputCombo.EditBoxWidth = 90;

	ReverbCombo.SetSize(CenterWidth, 1);
	ReverbCombo.WinLeft = CenterPos;
	ReverbCombo.EditBoxWidth = 90;

	ReverbSlider.SetSize(CenterWidth, 1);
	ReverbSlider.SliderWidth = 90;
	ReverbSlider.WinLeft = CenterPos;

	MuffleCheck.SetSize(CenterWidth-90+16, 1);
	MuffleCheck.WinLeft = CenterPos;
""")
    t = edit(t, "\t\tcase SoundVolumeSlider:\n", """\t\tcase OpenALCheck:
			SetAudioOption("UseOpenAL", string(OpenALCheck.bChecked));
			break;
		case OutputCombo:
			SetAudioOption("SoundOutput", string(OutputCombo.GetSelectedIndex()));
			break;
		case ReverbCombo:
			SetAudioOption("ReverbMode", string(ReverbCombo.GetSelectedIndex()));
			break;
		case ReverbSlider:
			SetAudioOption("ReverbVolume", string(int(ReverbSlider.Value)));
			break;
		case MuffleCheck:
			SetAudioOption("UseOcclusion", string(MuffleCheck.bChecked));
			break;
""", after=False)
    t = edit(t, "function SoundQualityChanged()", """function SetAudioOption(string Option, string Value)
{
	if(bAudioReady)
		GetPlayerOwner().ConsoleCommand("set ini:Engine.Engine.AudioDevice "$Option$" "$Value);
}

""", after=False)
    return edit(t, '     VoiceMessagesText="Voice Messages"\n', '''     OpenALText="3D Sound"
     OpenALHelp="Position sounds in 3D, with pitch changes, reverb and muffling. Unchecked uses the original, cheaper mixer."
     OutputText="Sound Output"
     OutputHelp="Auto uses Headphones for wired or Bluetooth headphones and Speakers for the tablet or HDMI. Headphones HQ is more precise but can cost frame rate."
     OutputModes(0)="Auto"
     OutputModes(1)="Speakers"
     OutputModes(2)="Headphones"
     OutputModes(3)="Headphones HQ"
     ReverbText="Reverb"
     ReverbHelp="Room echo. Map Rooms uses the rooms known for a map. Always adds a standard room where there is none."
     ReverbModes(0)="Off"
     ReverbModes(1)="Map Rooms"
     ReverbModes(2)="Always"
     ReverbVolumeText="Reverb Strength"
     ReverbVolumeHelp="How loud the room echo is. The middle is the normal strength."
     MuffleText="Muffle Through Walls"
     MuffleHelp="Sounds behind walls lose their treble and some volume."
''', after=False)


def tools_menu(t):
    """Remove "Show Log": it opens a Windows log window that does not exist here."""
    t = edit(t, "Console, TimeDemo, ShowLog;", "Console, TimeDemo;", replace=True)
    t = edit(t, "\tShowLog = AddMenuItem(LogName, None);\n", "", replace=True)
    t = edit(t, '\tcase ShowLog:\n\t\tGetPlayerOwner().ConsoleCommand("SHOWLOG");\n\t\tbreak;\n', "", replace=True)
    return edit(t, "\tcase ShowLog:\n\t\tUMenuMenuBar(GetMenuBar()).SetHelp(LogHelp);\n\t\tbreak;\n", "", replace=True)


def read_tables(data):
    """Names of everything a package imports and exports, to compare two builds."""
    def index(o):
        b = data[o]; o += 1
        neg, val, more, shift = b & 0x80, b & 0x3F, b & 0x40, 6
        while more:
            b = data[o]; o += 1
            val |= (b & 0x7F) << shift; more = b & 0x80; shift += 7
        return (-val if neg else val), o

    _, _, _, name_n, name_o, exp_n, exp_o, imp_n, imp_o = struct.unpack_from("<IIIIIIIII", data, 0)
    names, o = [], name_o
    for _ in range(name_n):
        length, o = index(o)
        names.append(data[o:o + length - 1].decode("latin-1")); o += length + 4
    imports, o = [], imp_o
    for _ in range(imp_n):
        _pkg, o = index(o)
        cls, o = index(o)
        outer = struct.unpack_from("<i", data, o)[0]; o += 4
        obj, o = index(o)
        imports.append((names[cls], outer, names[obj]))
    exports, o = [], exp_o
    for _ in range(exp_n):
        _cls, o = index(o)
        _sup, o = index(o)
        o += 4
        obj, o = index(o)
        o += 4
        size, o = index(o)
        if size > 0:
            _off, o = index(o)
        exports.append(names[obj])

    def path(i):
        cls, outer, obj = imports[i]
        return (path(-outer - 1) + "." if outer < 0 else "") + obj

    return {(imports[i][0], path(i)) for i in range(len(imports))}, set(exports)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--install", required=True, help="Windows UT99 folder containing System/UCC.exe")
    ap.add_argument("--work", required=True, help="new scratch folder outside the repo")
    args = ap.parse_args()
    work = os.path.abspath(args.work)
    if os.path.exists(work):
        sys.exit("work folder already exists: " + work)
    system = os.path.join(work, "System")
    shutil.copytree(os.path.join(args.install, "System"), system)
    base = subprocess.check_output(["git", "-C", REPO, "show", "%s:%s" % (BASE_COMMIT, ASSET)])
    package = os.path.join(system, "UMenu.u")
    open(package, "wb").write(base)

    pkg_dir = os.path.join(work, "UMenu")
    ucc = os.path.join(system, "UCC.exe")
    for kind, ext, folder in (("class", "uc", "Classes"), ("texture", "pcx", "Textures"), ("sound", "wav", "Sounds")):
        out = os.path.join(pkg_dir, folder)
        os.makedirs(out)
        subprocess.run([ucc, "batchexport", "UMenu.u", kind, ext, out], cwd=system, check=True,
                       stdout=subprocess.DEVNULL)

    edits = {"UMenuVideoClientWindow": video_window, "UMenuToolsMenu": tools_menu,
             "UMenuAudioClientWindow": audio_window}
    for source in glob.glob(os.path.join(pkg_dir, "Classes", "*.uc")):
        text = open(source, encoding="latin-1", newline="").read().replace("\r\n", "\n")

        # Point every #exec import at the file exported above, which is named after the object.
        def fix_exec(m):
            folder, ext = ("Textures", "pcx") if m.group(1) == "TEXTURE" else ("Sounds", "wav")
            line = m.group(0)
            name = re.search(r"\bNAME=(\w+)", line).group(1)
            return re.sub(r'\bFILE="?[^\s"]+"?', lambda _: "FILE=%s\\%s.%s" % (folder, name, ext), line)

        text = re.sub(r"(?m)^#exec (TEXTURE|AUDIO) IMPORT .*$", fix_exec, text)
        name = os.path.splitext(os.path.basename(source))[0]
        if name in edits:
            text = edits.pop(name)(text)
        open(source, "w", encoding="latin-1", newline="\r\n").write(text)
    if edits:
        sys.exit("classes not exported: %s" % ", ".join(edits))

    # Stop the package list at UMenu; "make" would otherwise go on to packages it cannot load here.
    ini = os.path.join(system, "UnrealTournament.ini")
    lines, seen = [], False
    for line in open(ini, encoding="latin-1", newline=""):
        if line.startswith("EditPackages="):
            if seen:
                continue
            seen = line.strip() == "EditPackages=UMenu"
        lines.append(line)
    open(ini, "w", encoding="latin-1", newline="").write("".join(lines))

    os.remove(package)  # "make" compiles only the packages that are missing
    subprocess.run([ucc, "make"], cwd=system, check=True)
    if not os.path.isfile(package):
        sys.exit("UCC make did not produce UMenu.u")
    built = bytearray(open(package, "rb").read())
    built[4] = 68  # UCC 436 stamps version 69; the game is version 400 (68)

    old_imports, old_exports = read_tables(base)
    new_imports, new_exports = read_tables(bytes(built))
    print("new imports:", sorted(new_imports - old_imports))
    print("dropped imports:", sorted(old_imports - new_imports))
    print("new exports:", sorted(new_exports - old_exports))
    print("dropped exports:", sorted(old_exports - new_exports))
    open(os.path.join(REPO, ASSET), "wb").write(built)
    print("wrote %s (%d bytes, was %d)" % (ASSET, len(built), len(base)))


if __name__ == "__main__":
    main()
