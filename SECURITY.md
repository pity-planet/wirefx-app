# Security and privacy

**.wirefx sends nothing.** It has no account, no telemetry, no crash reports, no update check and no advertising. It works without the internet. JUCE is built without its web browser and without curl.

**What it keeps, on your computer only**

- rigs, recordings and loops you save, in `.wirefx` in your Documents and Music folders, or the folder you chose
- settings and favorites, in the settings folder of your user account

To remove everything, delete these folders and the app.

**What it opens.** Rigs, sound files, NAM captures and impulse responses are read as data. A file from a stranger can still be damaged or made to cause harm, so open only files you trust. The same goes for a plug-in inside a DAW: it has the rights of the DAW.

**Downloads.** Test builds are not signed. Take them only from the project's own page and compare the checksum there.

## Reporting a weakness

Do not open a public issue for a weakness that others could use. Use "Report a vulnerability" on the Security page of the repository. Say which version, which file or step causes it, and what happens. This is a free project of volunteers: there is no promised answer time and no reward. Only the newest version gets fixes.
