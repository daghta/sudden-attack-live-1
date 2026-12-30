/* Stand-in for Netmarble's libcomservice2.dll.
 *
 * GameServer.exe imports five symbols from that DLL through
 * source/Server/NetmarbleLib/CPSSOLib_MT.lib, so the Windows loader refuses to
 * start the exe (0xC0000135, STATUS_DLL_NOT_FOUND) when the DLL is absent. The
 * real DLL is Netmarble's and is not part of this repository.
 *
 * The five functions are reached only from NetmarbleLib/CPSSOLib.h's
 * GetCPCookieValue / IsCPTimeOut, which GameServer/Player/State/Login/Init.cpp
 * calls inside the Netmarble CP-cookie login handler, and that handler returns
 * immediately when CanLoginNetmarble() is false. With NetmarbleLogin=0 in
 * Config.ini none of them is ever called.
 *
 * These bodies do nothing. They exist so the loader can bind the import table
 * and the rest of the server can be observed. Any Netmarble CP-cookie login
 * through this build would silently fail.
 */

int desEncryptString(const char *in, char *out, int len) { (void)in; (void)out; (void)len; return 0; }
int desDecryptString(const char *in, char *out, int len) { (void)in; (void)out; (void)len; return 0; }
int tdesEncryptString(const char *in, char *out, int len) { (void)in; (void)out; (void)len; return 0; }
int tdesDecryptString(const char *in, char *out, int len) { (void)in; (void)out; (void)len; return 0; }
int sha1HashString(const char *in, char *out, int len) { (void)in; (void)out; (void)len; return 0; }
