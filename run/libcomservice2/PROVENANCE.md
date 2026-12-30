# libcomservice2.dll

The 2009 GameServer source links against Netmarble's `libcomservice2.dll`:
`source/Server/NetmarbleLib/CPSSOLib_MT.lib` is that DLL's import library, so
`GameServer.exe` will not load without it. It dies with exit code 0xC0000135
(STATUS_DLL_NOT_FOUND) before `main()` runs and never creates `Event.txt`.
The DLL is not built by `source/Server/Server.sln` and was never in this
repository.

This copy is the real binary, not a stub.

- File: `libcomservice2.dll`
- Size: 86,016 bytes
- PE: 32-bit DLL, file date 2007-08-13
- sha256: `6695298f61f75ddd37945ed994e03b59784234c017a770bb77f5ba26bb527260`
- Taken from: `SA_NEW.7z`, path `Development/Server/libcomservice2.dll`, the
  archive supplied for this project at
  https://www.mediafire.com/file/9fd6glm25f6ts7r/SA_NEW.7z/file
- Exports, which are exactly the five the server imports: `desDecryptString`,
  `desEncryptString`, `sha1HashString`, `tdesDecryptString`, `tdesEncryptString`

The five functions are reached only from `NetmarbleLib/CPSSOLib.h`'s
`GetCPCookieValue` and `IsCPTimeOut`, which `GameServer/Player/State/Login/Init.cpp`
calls inside the Netmarble CP-cookie login handler. That handler returns
immediately when `CanLoginNetmarble()` is false, and the run configuration sets
`NetmarbleLogin=0`, so the functions are never called there.

This is Netmarble's proprietary binary, not ours. It is here so the server in
this repository can run at all. If redistributing it in a public repository is a
problem, delete this file: the run workflow then stops again at "GameServer.exe
did not load" with 0xC0000135, and the DLL has to be supplied another way, for
example from the archive at run time.
