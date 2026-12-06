#include "ida.h"
#include "glob64.h"

/* functions the encoder references but our runs never reached: called in the DLL */
#define aA0 ((char *)(vp_dll + 0x20198))
#define aFb ((char *)(vp_dll + 0x201A0))
#define aLb ((char *)(vp_dll + 0x201A4))
#define aMo ((char *)(vp_dll + 0x20188))
#define aSn ((char *)(vp_dll + 0x2019C))
#define aSt ((char *)(vp_dll + 0x20190))

int __cdecl sub_10001000(int a1, int a2, int a3, int *a4);
int __cdecl sub_10001120(int a1, int a2, int a3, int *a4);
int __cdecl sub_10001240(int a1, int a2, int a3, int *a4, int a5, int a6);
int __cdecl sub_10001550(int a1, int a2, int a3, int *a4, char a5, int a6);
double __cdecl sub_10001860(int a1, double a2);
double __cdecl sub_100018E0(int a1, int a2, double a3);
double __cdecl sub_10001930(int a1, double a2);
double __cdecl sub_10001AF0(int a1, int a2, double a3);
int __cdecl sub_10001C80(int a1);
int ENCGetChunkInfo();
int __cdecl ENCSetChunkInfo(int a1, int a2, int a3);
char __cdecl ENCSetParam(int a1, int a2);
int __cdecl ENCSetProgressor(int a1);
int (__cdecl *__cdecl sub_10002230(int a1))(int);
int __cdecl ENCSetChunkAllocator(int a1, int a2, int a3);
int __cdecl sub_10002270(int a1, int a2, int a3);
int __cdecl sub_100022A0(int a1, int a2, int a3);
int sub_10002300();
int sub_10002310();
int sub_10002450();
int sub_100024B0();
int __cdecl sub_100025C0(int a1);
int sub_10002690();
int *sub_10002790();
int sub_100027A0();
int sub_100027C0();
int __cdecl sub_100028C0(int a1);
int sub_10002A10();
int sub_10002A30();
int sub_10002A50();
int sub_10002A70();
int sub_10002A90();
int sub_10002C30();
int sub_10002C90();
int sub_10002CE0();
int sub_10002D10();
int sub_10002D30();
int sub_10002D70();
int sub_10002D90();
int sub_10002DB0();
unsigned int sub_10002DF0();
int sub_10002E50();
int __cdecl sub_10002ED0(int a1, int a2);
int sub_100030A0();
int __cdecl sub_100030C0(int *a1);
int __cdecl sub_10003110(int a1);
int sub_10003250();
void *sub_10003620();
int sub_10003630();
int sub_100036C0();
int sub_10003730();
int sub_10003780();
int __cdecl sub_100037B0(int *a1);
int sub_10003890();
int sub_100038E0();
int __cdecl sub_100038F0(int a1);
int __cdecl sub_10003900(int a1);
int sub_10003910();
int __cdecl sub_10003920(int a1);
int sub_10003970();
int __cdecl sub_10003A20(int a1, int a2, int a3, char a4);
int __cdecl sub_10003A90(int a1, int a2, int a3, int a4);
int sub_10003E10();
int sub_10003E50();
int __cdecl sub_10003EB0(int a1);
BOOL __cdecl sub_10003FA0(_BYTE *a1);
BOOL __cdecl sub_10003FD0(int a1);
BOOL __cdecl sub_10004030(int a1);
BOOL __cdecl sub_10004050(int a1);
int __cdecl sub_10004070(int a1);
int sub_100040B0();
int sub_10004100();
int sub_10004150();
int __cdecl sub_10004160(int a1, int a2, int a3);
BOOL __cdecl sub_100041B0(int a1, int a2);
int sub_10004230();
int sub_10004250();
int __cdecl sub_100042D0(int a1, int a2);
int __cdecl sub_10004330(_DWORD *a1);
int __cdecl sub_100044B0(_WORD *a1);
int __cdecl sub_10004E80(int a1, int a2);
int sub_10004EC0();
int sub_10004EE0();
int __cdecl sub_10004F90(int *a1);
int __cdecl sub_10005070(int *a1);
void sub_10005120();
int sub_10005140();
int __cdecl ENCSetMemAllocator(int a1, int a2, int a3);
int __cdecl sub_100059E0(int a1);
int __cdecl sub_10005A00(int a1, int a2);
int (__cdecl *__cdecl sub_10005A20(int a1))(int);
int ENCCreateCpu1Chunk();
int ENCCreateCpu3Chunk();
int ENCCreateHeaderChunk();
int sub_10005B60();
int sub_10005BE0();
int (__cdecl *__cdecl sub_10005DB0(int a1))(int);
int (__cdecl *sub_10005DD0())(int);
int sub_10005DF0();
char sub_10005E10();
int sub_10005EB0();
int sub_10005F60();
int sub_10005FA0();
int sub_10005FD0();
int sub_10006210();
int (__cdecl *__cdecl sub_100062B0(int a1))(int);
int ENCInitEncode();
BOOL __cdecl ENCCanEncode(int a1);
int __cdecl ENCGetEvent(int a1);
int __cdecl ENCStartEncode(int a1);
char ENCEndEncode();
int ENCGetStatus();
int __cdecl ENCModifyPhraseLoop(int a1, int a2, int a3);
int __cdecl ENCGetMaxSize(int a1, int a2);
int sub_10006C50();
int sub_10006C80();
int sub_10006C90();
char sub_10006CA0();
char sub_10006CB0();
char sub_10006CC0();
__int16 sub_10006CD0();
int sub_10006CE0();
int sub_10006CF0();
BOOL sub_10006D00();
char __cdecl sub_10006D10(char a1);
int sub_10006D20();
int __cdecl sub_10006D30(int a1);
int sub_10006D40();
int __cdecl sub_10006D50(int a1);
int sub_10006D60();
__int16 __cdecl sub_10006D70(__int16 a1);
__int16 __cdecl sub_10006D80(__int16 a1);
int sub_10006D90();
int __cdecl sub_10006DA0(int a1);
int sub_10006DC0();
int sub_10006DE0();
__int16 sub_10006DF0();
int sub_10006E00();
char sub_10006E10();
char sub_10006E20();
char sub_10006E30();
char sub_10006E40();
int sub_10006E50();
int __cdecl sub_10006E60(int a1);
int __cdecl sub_10006ED0(int a1);
int __cdecl sub_10006F40(int a1, int a2, int a3);
int __cdecl sub_10007030(int a1);
int (__cdecl *sub_100071E0())(int);
int sub_100071F0();
char __cdecl sub_100072A0(char a1);
int sub_100072B0();
int sub_100072E0();
int __cdecl sub_100079F0(int a1);
int __cdecl sub_10007A50(int *a1, int *a2, int *a3);
__int64 __cdecl sub_10007A90(int a1);
int __cdecl sub_10007AB0(_DWORD *a1);
int __cdecl sub_10007B30(int a1);
BOOL sub_10007B50();
int __cdecl sub_10007B90(int a1, int a2, int a3);
int __cdecl sub_10007BF0(char a1, char a2);
BOOL __cdecl sub_10007D80(int a1);
int (__cdecl *sub_10007DE0())(int);
char __cdecl sub_10007E00(char a1);
int __cdecl sub_10007E10(int a1);
int __cdecl sub_10007E30(unsigned int a1, _BYTE *a2);
__int64 sub_10007EA0();
int sub_10007F20();
__int64 sub_10007F80();
int __cdecl sub_10008290(int *a1, int *a2);
int sub_10008360();
int __cdecl sub_100083B0(int a1);
int __cdecl sub_100083D0(int a1);
unsigned int __cdecl sub_100083F0(int a1);
int __cdecl sub_10008410(int a1);
void sub_10008430();
int sub_100084C0();
int __cdecl sub_100084D0(char a1);
char __cdecl sub_100084F0(int a1, char a2);
int __cdecl sub_10008510(__int16 a1);
int __cdecl sub_10008530(int a1);
int __cdecl sub_10008560(int a1);
char __cdecl sub_100085A0(int a1, int a2);
int __cdecl sub_100085F0(unsigned int a1);
int sub_10008640();
int sub_10008690();
int __cdecl sub_10008780(int a1);
int __cdecl sub_100087C0(char a1);
int __cdecl sub_10008810(int a1);
int sub_10008870();
int sub_100088A0();
BOOL __cdecl sub_100088D0(int a1, int a2);
int (__cdecl *sub_10008920())(int);
BOOL sub_10008940();
int __cdecl sub_10008960(_WORD *a1, unsigned int a2);
int __cdecl sub_10008990(int a1, int a2);
char __cdecl sub_100089F0(char *a1, char *a2);
int __cdecl sub_10008A10(_BYTE *a1);
int __cdecl sub_10008AE0(unsigned int a1);
int __cdecl sub_10008C30(int a1, int a2);
int __cdecl sub_10008C70(int a1, int a2, int a3, int a4);
int (__cdecl *sub_10008D40())(int);
int __cdecl sub_10008D80(int a1);
int __cdecl sub_10009430(int a1);
int __cdecl sub_10009740(int a1);
unsigned int sub_10009750();
int __cdecl sub_100097D0(int a1);
int __cdecl sub_100097E0(int a1);
int sub_10009800();
int __cdecl sub_10009830(int a1);
int __cdecl sub_10009A70(int a1);
BOOL sub_10009B90();
int __cdecl sub_10009C20(int *a1);
int __cdecl sub_10009D80(int *a1, int a2);
int __cdecl sub_10009E80(int a1, int a2);
int __cdecl sub_1000A050(int a1, int a2);
double __cdecl sub_1000A0B0(double a1);
int __cdecl sub_1000A100(double a1);
double __cdecl sub_1000A250(int a1, int a2, int a3);
double __cdecl sub_1000A270(double a1);
double __cdecl sub_1000A310(int a1);
double __cdecl sub_1000A350(int a1);
int __cdecl sub_1000A410(__int16 *a1);
int __cdecl sub_1000A420(__int16 *a1);
double __cdecl sub_1000A430(__int16 *a1);
double __cdecl sub_1000A490(__int16 *a1);
void __cdecl sub_1000A4C0(int a1, int a2, int a3);
double __cdecl sub_1000A5B0(int a1);
int __cdecl sub_1000A620(int a1, char *a2, int a3);
int __cdecl sub_1000AD00(int a1, int a2, int a3, int a4);
int __cdecl sub_1000AD40(int a1, int a2, int a3, _DWORD *a4, int a5, int a6);
int __cdecl sub_1000AEE0(int a1, int a2, int a3, int *a4, int a5);
void __cdecl sub_1000AF10(int a1, int a2);
int __cdecl sub_1000AFC0(int a1, int a2, int a3, int a4, char a5, int a6);
int __cdecl sub_1000B060(int a1);
void sub_1000B250();
int __cdecl sub_1000B350(int a1);
int __cdecl sub_1000B3F0(double a1);
double __cdecl sub_1000B430(int a1, int *a2);
int sub_1000B6D0();
void sub_1000BB00();
int sub_1000BB60();
int sub_1000BC80();
int __cdecl sub_1000BD50(int a1, int a2, int a3, int a4);
int __cdecl sub_1000BE20(int a1, int a2, int a3, int a4);
int __cdecl sub_1000C090(int a1, int a2, int a3, int a4);
int __cdecl sub_1000C1E0(int a1, int a2, int a3, int a4);
int __cdecl sub_1000C210(_WORD a1);
int __cdecl sub_1000C220(int a1);
int __cdecl sub_1000C260(int a1);
_DWORD *__cdecl sub_1000C2C0(double *a1, int a2, int a3, _DWORD *a4);
_DWORD *__cdecl sub_1000C340(double *a1, int a2, _DWORD *a3);
int __cdecl sub_1000C390(int a1, int a2, int a3, int a4);
_DWORD *__cdecl sub_1000C480(__int16 *a1, int a2, int a3, unsigned int *a4, _DWORD *a5);
int __cdecl sub_1000C520(int a1, int a2, int a3, int a4);
unsigned int *__cdecl sub_1000C610(double *a1, int a2, int a3, unsigned int *a4, unsigned int *a5);
int __cdecl sub_1000C6E0(int a1);
int __cdecl sub_1000C6F0(int a1);
int __cdecl sub_1000C700(int a1, int a2, int a3, int *a4);
int __cdecl sub_1000C780(unsigned int *a1, unsigned int *a2, unsigned int *a3);
int __cdecl sub_1000C940(int a1, int a2);
int __cdecl sub_1000CBE0(_WORD *a1, double *a2, int a3, int a4);
int __cdecl sub_1000CC60(int a1, __int16 a2, char a3);
int *sub_1000CCF0();
int __cdecl sub_1000CDB0(int a1, int a2);
int __cdecl sub_1000CDE0(int a1, __int16 a2, char a3);
int __cdecl sub_1000CE00(int a1, int *a2);
int __cdecl sub_1000D0B0(int a1, int a2);
void nullsub_2();
int __cdecl sub_1000D130(int a1, int a2);
int *__cdecl sub_1000D160(int a1, __int16 a2, char a3, int a4);
unsigned int *__cdecl sub_1000D1D0(unsigned int *a1, _DWORD *a2, _DWORD *a3);
int __cdecl sub_1000D210(int *a1, int *a2, int *a3);
int __cdecl sub_1000D250(_DWORD *a1, _DWORD *a2, int a3);
int __cdecl sub_1000D330(_DWORD *a1, int a2, int a3, unsigned int a4);
int __cdecl sub_1000D3B0(int a1, int a2);
int __cdecl sub_1000D4D0(int (__cdecl *a1)(int), int a2, int a3);
int __cdecl sub_1000D520(int a1, int a2, int a3);
int sub_1000D570();
int __cdecl sub_1000D5C0(int a1);
int __cdecl sub_1000D5F0(int a1);
int sub_1000D790();
int __cdecl sub_1000D7B0(_DWORD *a1);
signed int __cdecl sub_1000D900(int a1, int a2);
int __cdecl sub_1000D920(int a1, int a2, int a3);
int __cdecl sub_1000D9C0(int a1, int a2, int a3, char a4);
_BYTE sub_1000DA90();
int __cdecl sub_1000DAC0(int a1, int a2, int a3);
int __cdecl sub_1000DAF0(int a1);
int __cdecl sub_1000DB90(int a1);
int __cdecl sub_1000DD20(int a1, int a2);
int __cdecl sub_1000DE50(int a1, int a2, int a3);
int (__cdecl *sub_1000DEB0())(int);
int __cdecl sub_1000DF10(int a1, int *a2);
__int16 *__cdecl sub_1000E030(__int16 *a1, int a2, int a3);
int __cdecl OctConstruct(int a1, int a2, int a3);
int (__cdecl *OctDestruct())(int);
int (__cdecl *sub_1000E290())(int);
int __cdecl sub_1000E300(int a1);
int OctGetTotalSamples();
int __cdecl sub_1000E350(signed int a1);
int __cdecl OctGetBandAdrs(int a1, int a2);
int __cdecl OctDivide(unsigned int a1);
int __cdecl sub_1000E410(int a1, char a2, int a3, int a4);
int __cdecl sub_1000E440(int a1);
int __cdecl sub_1000EAD0(int a1);
int __cdecl sub_1000EC10(int a1, int a2, int a3, int a4);
int __cdecl sub_1000EC70(int a1, int a2);
int __cdecl sub_1000ECD0(int a1, int a2);
int __cdecl sub_1000EDE0(int a1, int a2, char *a3, int a4);
int __cdecl sub_1000EEC0(int a1, int a2);
double __cdecl sub_1000EF00(__int16 *a1, double *a2, int a3);
int __cdecl sub_1000F030(__int16 *a1, double *a2, int a3, int a4);
double __cdecl sub_1000F370(__int16 *a1, int a2, int a3);
__int16 __cdecl sub_1000F3C0(int a1);
int __cdecl OctReSynth(int *a1, int a2, int a3);
int __cdecl sub_1000F680(int a1, int a2, unsigned *A3_, int a4);
int __cdecl sub_1000F980(int a1, int *a2, int a3);
void __cdecl sub_100102F0(_WORD *a1, __int16 *a2, int a3);
void __cdecl sub_10010320(int *a1, int *a2, int a3);
int __cdecl sub_10010340(char *a1, int a2);
int __cdecl sub_10010360(void *a1, int a2);
int __cdecl sub_10010380(int a1, int a2, int a3, int a4);
void sub_100103E0();
int __cdecl sub_10010450(unsigned int a1, int a2);
int __cdecl sub_10010490(int a1);
int __cdecl sub_10010570(int a1);
int sub_100105C0();
int __cdecl sub_100106C0(int a1);
signed int __cdecl sub_10010730(int a1, int a2);
int __cdecl sub_10010750(int a1, int a2);
void __cdecl sub_10010780(int a1, int a2, int a3);
int __cdecl sub_10010840(int a1);
void nullsub_1();
int __cdecl sub_10010880(int a1, int *a2);
int __cdecl sub_10010B40(int a1, int *a2);
int __cdecl sub_10010FE0(int *a1);
int __cdecl sub_10011030(int a1);
int __cdecl sub_10011060(int a1, int a2, int *a3);
int __cdecl sub_10011100(int a1, char a2, char a3, __int16 a4, int a5, int a6, int a7, int a8);
int __cdecl sub_10011140(int a1, int a2);
int __cdecl sub_100111C0(__int16 *a1, int a2);
int __cdecl sub_10011200(int a1, int a2);
int (__cdecl *sub_10011300())(int);
int __cdecl sub_10011370(int a1, int a2);
int __cdecl sub_100113B0(int a1, int a2, int a3);
int __cdecl sub_10011880(int a1);
int __cdecl sub_100118A0(int a1, int a2, int a3, char a4);
int __cdecl sub_10011970(int a1);
int __cdecl sub_10011A40(int a1, int *a2, int *a3);
int __cdecl sub_10011B70(int a1, int a2, int *a3);
int __cdecl sub_10011E30(int *a1);
int __cdecl sub_10011F40(int a1, int *a2, int a3, int a4);
int __cdecl sub_10012200(int a1, int a2);
int *sub_100123B0();
int __cdecl sub_100124C0(int *a1, int a2);
int __cdecl sub_10012580(int a1);
int __cdecl sub_100125E0(int a1, int a2);
int __cdecl sub_10012770(int a1);
int sub_10012790();
int __cdecl sub_10012850(int a1, int a2, int a3);
int sub_10012890();
int __cdecl sub_10012940(int *a1, char a2);
int *__cdecl sub_10012AB0(int a1, int a2);
int __cdecl sub_10012BC0(int a1, int a2, int *a3, int a4);
int __cdecl sub_10012C90(__int16 *a1, int a2);
int sub_10012CD0();
int sub_10012D10();
int __cdecl PolConstruct(int a1, int a2, int a3);
int (__cdecl *PolDestruct())(int);
int PolGetTotalSamples();
int __cdecl sub_10012EB0(int a1);
int __cdecl PolGetBandAdrs(int a1);
int PolPadZero();
int __cdecl PolDivide(int a1);
int __cdecl sub_10012FD0(_DWORD *a1);
int __cdecl sub_10013070(int *a1, int a2);
int *__cdecl sub_100130C0(_DWORD *a1);
int __cdecl sub_10013240(int a1, int a2);
int __cdecl sub_10013320(int a1, int a2);
int __cdecl sub_10013400(int *a1, int *a2);
int __cdecl sub_10013480(int *a1, int a2);
void __cdecl sub_100134F0(int *a1);
char __cdecl sub_10013620(int *a1);
int __cdecl sub_100137C0(int *a1);
int __cdecl sub_10013910(int *a1);
void __cdecl sub_10013B30(int *a1, int *a2);
void __cdecl sub_10013C50(int *a1, int *a2);
int __cdecl sub_10013E30(int a1, int *a2);
int __cdecl sub_10013F20(int a1, int *a2);
int __cdecl sub_10014070(int *a1);
signed int __cdecl sub_10014090(_DWORD *a1);
int __cdecl sub_10014140(_DWORD *a1);
void __cdecl sub_10014290(int a1, int a2, int a3);
int __cdecl sub_100142E0(int a1, int a2, int *a3);
int __cdecl sub_10014340(int a1, int a2, int *a3);
int __cdecl sub_100143C0(int a1, int a2, int *a3);
int __cdecl sub_10014420(int a1, int a2, int *a3);
int __cdecl sub_100144A0(__int16 *a1, int *a2, int a3, int a4);
int __cdecl sub_100145C0(__int16 *a1, int *a2, int a3, int a4);
int __cdecl sub_10014640(double *a1, int a2, int *a3, int *a4);
int __cdecl sub_10014860(double *a1, int a2, int *a3, int *a4);
__int64 __cdecl sub_100149C0(int a1, _WORD *a2, int a3);
double __cdecl sub_10014A00(double a1, double a2);
double __cdecl sub_10014A40(double a1, double a2);
__int16 __cdecl sub_10014A60(double a1);
int __cdecl RDACCompress(_BYTE *a1, int a2, int a3);
int __cdecl sub_100159E0(_BYTE *a1, __int16 *a2, int a3);
int __cdecl sub_10015B80(_BYTE *a1, __int16 *a2, int a3);
int __cdecl sub_10015D70(_BYTE *a1, __int16 *a2, int a3);
int __cdecl sub_10016100(__int16 *a1, int a2, int *a3);
int __cdecl sub_10016220(int a1, int a2, char a3);
int __cdecl sub_100162D0(int a1);
int __cdecl sub_100162E0(char a1);
int __cdecl RDACExpand(_BYTE *a1, int a2, int a3);
int __cdecl sub_10016630(int a1, unsigned int a2, _WORD *a3, int a4);
int __cdecl sub_100167B0(int a1, unsigned int a2, _WORD *a3, int a4);
int __cdecl sub_10016960(int a1, unsigned int a2, _WORD *a3, int a4);
int __cdecl sub_10016DF0(int a1);
int (__cdecl *__cdecl sub_100022D0(int a1, int a2))(int, int);
char __cdecl sub_10002440(char a1);
int (__cdecl *sub_10002660())(int, int);
int (__cdecl *sub_100029E0())(int, int);
int __cdecl sub_10003390(int a1);
int __cdecl sub_100039A0(int a1, int a2, int a3, char a4, char a5);
int __cdecl sub_10003B50(int a1, int a2, char a3, char a4, int a5);
int sub_10004140();
int __cdecl sub_10004180(int a1, int a2, int a3);
int __cdecl sub_100052F0(unsigned int a1);
int sub_10005BD0();
int (__cdecl *sub_10006340())(int, int);
int sub_10006790();
char __cdecl sub_10006DB0(char a1);
char __cdecl sub_10006DD0(char a1);
int (__cdecl *sub_100071B0())(int, int);
int __cdecl sub_10007C80(int a1, int a2);
int __cdecl sub_10008300(int a1);
int __cdecl sub_10008BB0(int a1, int a2, int a3, int a4, int a5, int a6, int a7, int a8);
int __cdecl sub_10008C60(int a1);
double __cdecl sub_1000A3D0(int a1);
int __cdecl sub_1000B770(int a1);
int __cdecl sub_1000B7A0(int a1, int a2, double *a3);
double __cdecl sub_1000B850(int a1, int *a2, int a3);
double __cdecl sub_1000BAD0(double *a1, double *a2, int a3);
int __cdecl sub_1000BF20(int a1, int a2);
int __cdecl sub_1000BF50(int a1, int a2, int a3);
int __cdecl sub_1000C060(int *a1);
int __cdecl sub_1000D0F0(int a1);
int __cdecl sub_1000D500(int a1);
int __cdecl sub_1000D510(float a1);
void __cdecl sub_1000DFB0(int a1, _WORD *a2, int a3);
int sub_1000FB30();
int sub_10015450();
int __cdecl sub_10015760(_BYTE *a1, __int16 *a2);
int __cdecl sub_10015860(_BYTE *a1, __int16 *a2, int a3);
int __cdecl sub_10015F40(_BYTE *a1, __int16 *a2, int a3);
int __cdecl sub_10016400(int a1, int a2, _WORD *a3);
int __cdecl sub_100164D0(int a1, unsigned int a2, _WORD *a3, int a4);
int __cdecl sub_10016AF0(int a1, unsigned int a2, _WORD *a3, int a4);
int __cdecl sub_10016C60(int a1, unsigned int a2, _WORD *a3, int a4);
int __cdecl sub_1000C040(int a1);
double __cdecl sub_1000A390(int a1);

// ---- 10001000 sub_10001000
int __cdecl sub_10001000(int a1, int a2, int a3, int *a4)
{
  int v4; // edi
  int v5; // ebx
  int v6; // edx
  int v7; // eax
  int *v8; // ebp
  int v9; // esi
  int v10; // eax
  bool v11; // sf
  int v12; // ecx
  int result; // eax
  bool v14; // cc

  v4 = a2;
  v5 = a3;
  a2 = 0;
  v6 = *(__int16 *)(a1 + 2 * v4);
  v7 = a1 + 2 * v4;
  a1 = v6;
  if ( a3 < 0 || v4 == a3 )
    return -1;
  if ( a4 != nullptr )
  {
    if ( *a4 == 1 )
      v8 = &a1;
    else
      v8 = *a4 == 2 ? &a3 : &a2;
  }
  else
  {
    v8 = &a2;
  }
  if ( v4 < a3 )
    return -1;
  v9 = v7;
  while ( 1 )
  {
    v10 = *(__int16 *)(v9 - 2);
    v9 -= 2;
    --v4;
    a3 = v10;
    if ( v6 != 0 && v10 != 0 )
    {
      if ( v6 >= 0 )
      {
        v11 = v10 < 0;
      }
      else
      {
        v11 = v10 < 0;
        if ( v10 > 0 )
          goto LABEL_16;
      }
      if ( !v11 || v6 <= 0 )
      {
        v12 = 0;
        goto LABEL_17;
      }
    }
LABEL_16:
    v12 = 1;
LABEL_17:
    if ( *v8 <= 0 && v12 == 1 )
      break;
    v6 = v10;
    a1 = v10;
    if ( v4 < v5 )
      return -1;
  }
  if ( a4 == nullptr )
    goto LABEL_35;
  if ( v6 != 0 )
  {
    if ( v6 >= 0 )
      *a4 = 2;
    else
      *a4 = 1;
LABEL_35:
    if ( v6 < 0 )
      v6 = -v6;
    goto LABEL_37;
  }
  if ( v10 == 0 )
  {
    *a4 = 0;
    return v4;
  }
  if ( v10 >= 0 )
    *a4 = 1;
  else
    *a4 = 2;
LABEL_37:
  if ( v10 < 0 )
    v10 = -v10;
  v14 = v6 < v10;
  result = v4 + 1;
  if ( !v14 )
    return v4;
  return result;
}

// ---- 10001120 sub_10001120
int __cdecl sub_10001120(int a1, int a2, int a3, int *a4)
{
  int v4; // edi
  int v5; // ebx
  int v6; // edx
  int v7; // eax
  int *v8; // ebp
  int v9; // esi
  int v10; // eax
  bool v11; // sf
  int v12; // ecx
  int result; // eax
  bool v14; // cc

  v4 = a2;
  v5 = a3;
  a2 = 0;
  v6 = *(__int16 *)(a1 + 2 * v4);
  v7 = a1 + 2 * v4;
  a1 = v6;
  if ( a3 < 0 || v4 == a3 )
    return -1;
  if ( a4 != nullptr )
  {
    if ( *a4 == 1 )
      v8 = &a3;
    else
      v8 = *a4 == 2 ? &a1 : &a2;
  }
  else
  {
    v8 = &a2;
  }
  if ( v4 > a3 )
    return -1;
  v9 = v7;
  while ( 1 )
  {
    v10 = *(__int16 *)(v9 + 2);
    v9 += 2;
    ++v4;
    a3 = v10;
    if ( v6 != 0 && v10 != 0 )
    {
      if ( v6 >= 0 )
      {
        v11 = v10 < 0;
      }
      else
      {
        v11 = v10 < 0;
        if ( v10 > 0 )
          goto LABEL_16;
      }
      if ( !v11 || v6 <= 0 )
      {
        v12 = 0;
        goto LABEL_17;
      }
    }
LABEL_16:
    v12 = 1;
LABEL_17:
    if ( *v8 <= 0 && v12 == 1 )
      break;
    v6 = v10;
    a1 = v10;
    if ( v4 > v5 )
      return -1;
  }
  if ( a4 == nullptr )
    goto LABEL_35;
  if ( v6 != 0 )
  {
    if ( v6 >= 0 )
      *a4 = 1;
    else
      *a4 = 2;
LABEL_35:
    if ( v6 < 0 )
      v6 = -v6;
    goto LABEL_37;
  }
  if ( v10 == 0 )
  {
    *a4 = 0;
    return v4;
  }
  if ( v10 >= 0 )
    *a4 = 2;
  else
    *a4 = 1;
LABEL_37:
  if ( v10 < 0 )
    v10 = -v10;
  v14 = v6 < v10;
  result = v4 - 1;
  if ( !v14 )
    return v4;
  return result;
}

// ---- 10001240 sub_10001240
int __cdecl sub_10001240(int a1, int a2, int a3, int *a4, int a5, int a6)
{
  char frame_[72] __attribute__((aligned(8)));
#define v13 (*(int *)(frame_ + 4))
#define v14 (*(double *)(frame_ + 8))
#define v15 (*(double *)(frame_ + 8))
#define v16 (*(double *)(frame_ + 16))
#define v17 (*(double *)(frame_ + 24))
#define v18 (*(double *)(frame_ + 32))
#define v19 (*(double *)(frame_ + 40))
#define v20 (*(double *)(frame_ + 48))
#define v21 (*(double *)(frame_ + 56))
#define v22 (*(double *)(frame_ + 64))
  int v6; // esi
  double *v7; // edx
  int v8; // ebx
  double v9; // st7
  int result; // eax
  int (__cdecl *v11)(int, int, double); // [esp+10h] [ebp-48h]
  double *v12; // [esp+14h] [ebp-44h]










  int v23; // [esp+70h] [ebp+18h]

  v19 = 0.0;
  v11 = sub_100018E0;
  if ( a6 != 1 )
    v11 = sub_10001AF0;
  v6 = a2 >> a5;
  v21 = 1.0 / (double)a5;
  v14 = (double)(a2 - (a2 >> a5 << a5)) * v21;
  v16 = ((double (__cdecl *)(int, int, double))v11)(a1, a2 >> a5, v14);
  v23 = 1 << a5;
  if ( a4 == nullptr )
  {
    v7 = &v19;
LABEL_10:
    v12 = v7;
    goto LABEL_11;
  }
  if ( *a4 == 1 )
  {
    v7 = &v16;
    goto LABEL_10;
  }
  if ( *a4 == 2 )
    v12 = &v20;
  else
    v12 = &v19;
LABEL_11:
  v8 = a2 - a3;
  if ( a2 - a3 <= 0 )
    return -1;
  while ( 1 )
  {
    v9 = ((double (__cdecl *)(int, int, double))v11)(a1, --v6, v14);
    v20 = v9;
    if ( *v12 <= 0.0 && v9 * v16 <= 0.0 )
      break;
    v16 = v9;
    v8 -= v23;
    if ( v8 <= 0 )
      return -1;
  }
  if ( a4 != nullptr )
  {
    if ( v16 == 0.0 )
    {
      if ( v9 == 0.0 )
      {
        *a4 = 0;
        goto LABEL_27;
      }
      if ( v9 >= 0.0 )
      {
        if ( v9 > 0.0 )
          *a4 = 1;
        goto LABEL_27;
      }
    }
    else
    {
      if ( v16 < 0.0 )
      {
        *a4 = 1;
        goto LABEL_27;
      }
      if ( v16 <= 0.0 )
        goto LABEL_28;
    }
    *a4 = 2;
  }
LABEL_27:
  if ( v16 <= 0.0 )
  {
LABEL_28:
    v13 = -1;
    if ( v9 >= 0.0 )
      goto LABEL_30;
  }
  v13 = 1;
LABEL_30:
  v18 = v14;
  v17 = v14 + 1.0;
  if ( v17 - v14 >= v21 )
  {
    v22 = (double)v13;
    do
    {
      v15 = (v18 + v17) * 0.5;
      v9 = ((double (__cdecl *)(int, int, double))v11)(a1, v6, v15);
      if ( v22 * v9 <= 0.0 )
      {
        v20 = v9;
        v18 = v15;
      }
      else
      {
        v16 = v9;
        v9 = v20;
        v17 = v15;
      }
    }
    while ( v17 - v18 >= v21 );
  }
  if ( (v9 + v16) * (double)v13 <= 0.0 )
    v19 = v17;
  else
    v19 = v18;
  (void)((double (__cdecl *)(int, int, double))v11)(a1, v6, v17);
  (void)((double (__cdecl *)(int, int, double))v11)(a1, v6, v18);
  result = v23 * v6 + (__int64)((double)v23 * v19);
  if ( result < a3 )
    return -1;
  return result;
}
#undef v13
#undef v14
#undef v15
#undef v16
#undef v17
#undef v18
#undef v19
#undef v20
#undef v21
#undef v22


// ---- 10001550 sub_10001550
int __cdecl sub_10001550(int a1, int a2, int a3, int *a4, char a5, int a6)
{
  char frame_[72] __attribute__((aligned(8)));
#define v14 (*(int *)(frame_ + 4))
#define v15 (*(double *)(frame_ + 8))
#define v16 (*(double *)(frame_ + 8))
#define v17 (*(double *)(frame_ + 16))
#define v18 (*(double *)(frame_ + 24))
#define v19 (*(double *)(frame_ + 32))
#define v20 (*(double *)(frame_ + 40))
#define v21 (*(double *)(frame_ + 48))
#define v22 (*(double *)(frame_ + 56))
#define v23 (*(double *)(frame_ + 64))
  int v6; // esi
  double *v7; // edx
  int v8; // edi
  double v9; // st7
  int result; // eax
  int v11; // esi
  int (__cdecl *v12)(int, int, double); // [esp+10h] [ebp-48h]
  double *v13; // [esp+14h] [ebp-44h]










  int v24; // [esp+70h] [ebp+18h]

  v20 = 0.0;
  v12 = sub_100018E0;
  if ( a6 != 1 )
    v12 = sub_10001AF0;
  v6 = a2 >> a5;
  v22 = 1.0 / (double)(1 << a5);
  v15 = (double)(a2 - (a2 >> a5 << a5)) * v22;
  v17 = ((double (__cdecl *)(int, int, double))v12)(a1, a2 >> a5, v15);
  v24 = 1 << a5;
  if ( a4 == nullptr )
  {
    v7 = &v20;
LABEL_10:
    v13 = v7;
    goto LABEL_11;
  }
  if ( *a4 == 1 )
  {
    v7 = &v21;
    goto LABEL_10;
  }
  if ( *a4 == 2 )
    v13 = &v17;
  else
    v13 = &v20;
LABEL_11:
  v8 = a3 - a2;
  if ( a3 - a2 <= 0 )
    return -1;
  while ( 1 )
  {
    v9 = ((double (__cdecl *)(int, int, double))v12)(a1, ++v6, v15);
    v21 = v9;
    if ( *v13 <= 0.0 && v9 * v17 <= 0.0 )
      break;
    v17 = v9;
    v8 -= v24;
    if ( v8 <= 0 )
      return -1;
  }
  if ( a4 != nullptr )
  {
    if ( v17 == 0.0 )
    {
      if ( v9 == 0.0 )
      {
        *a4 = 0;
        goto LABEL_27;
      }
      if ( v9 >= 0.0 )
      {
        if ( v9 > 0.0 )
          *a4 = 2;
        goto LABEL_27;
      }
    }
    else
    {
      if ( v17 < 0.0 )
      {
        *a4 = 2;
        goto LABEL_27;
      }
      if ( v17 <= 0.0 )
        goto LABEL_28;
    }
    *a4 = 1;
  }
LABEL_27:
  if ( v17 <= 0.0 )
  {
LABEL_28:
    v14 = 1;
    if ( v9 >= 0.0 )
      goto LABEL_30;
  }
  v14 = -1;
LABEL_30:
  v18 = v15;
  v11 = v6 - 1;
  v19 = v15 + 1.0;
  if ( v19 - v15 >= v22 )
  {
    v23 = (double)v14;
    do
    {
      v16 = (v19 + v18) * 0.5;
      v9 = ((double (__cdecl *)(int, int, double))v12)(a1, v11, v16);
      if ( v23 * v9 <= 0.0 )
      {
        v17 = v9;
        v9 = v21;
        v18 = v16;
      }
      else
      {
        v21 = v9;
        v19 = v16;
      }
    }
    while ( v19 - v18 >= v22 );
  }
  if ( (v9 + v17) * (double)v14 <= 0.0 )
    v20 = v19;
  else
    v20 = v18;
  (void)((double (__cdecl *)(int, int, double))v12)(a1, v11, v18);
  (void)((double (__cdecl *)(int, int, double))v12)(a1, v11, v19);
  result = v24 * v11 + (__int64)((double)v24 * v20);
  if ( result > a3 )
    return -1;
  return result;
}
#undef v14
#undef v15
#undef v16
#undef v17
#undef v18
#undef v19
#undef v20
#undef v21
#undef v22
#undef v23


// ---- 10001860 sub_10001860
double __cdecl sub_10001860(int a1, double a2)
{
  if ( a1 != 0 && a2 >= 0.0 )
    return (double)*(__int16 *)(a1 + 2 * (__int64)a2) * (1.0 - (a2 - (double)(unsigned int)(__int64)a2))
         + (double)*(__int16 *)(a1 + 2 * (__int64)a2 + 2) * (a2 - (double)(unsigned int)(__int64)a2);
  else
    return 0.0;
}

// ---- 100018e0 sub_100018E0
double __cdecl sub_100018E0(int a1, int a2, double a3)
{
  return (double)*(__int16 *)(a1 + 2 * ((__int64)a3 + a2)) * (1.0 - (a3 - (double)(int)(__int64)a3))
       + (double)*(__int16 *)(a1 + 2 * ((__int64)a3 + a2) + 2) * (a3 - (double)(int)(__int64)a3);
}

// ---- 10001930 sub_10001930
double __cdecl sub_10001930(int a1, double a2)
{
  unsigned int v2; // esi
  double i; // st7
  double v4; // st7
  unsigned int v5; // ecx
  double v6; // st6
  double v7; // st5
  double v8; // st4
  double v9; // st3
  double v10; // st2
  int v11; // eax
  double v12; // st1
  double v14; // [esp+14h] [ebp+8h]

  if ( a1 == 0 || a2 < 0.0 )
    return 0.0;
  v2 = (__int64)a2;
  for ( i = a2 - (double)v2; i >= 1.0; ++v2 )
    i = i - 1.0;
  for ( ; i < 0.0; --v2 )
    i = i + 1.0;
  v4 = i * 8.0;
  v5 = 8 * (__int64)v4;
  v6 = (double)*(__int16 *)(a1 + 2 * v2 + 6);
  v7 = (double)*(__int16 *)(a1 + 2 * v2 + 4);
  v8 = (double)*(__int16 *)(a1 + 2 * v2 + 2);
  v9 = (double)*(__int16 *)(a1 + 2 * v2 - 2);
  v10 = (double)*(__int16 *)(a1 + 2 * v2 - 4);
  v14 = (double)*(__int16 *)(a1 + 2 * v2);
  v11 = (__int64)v4 + 1;
  v12 = v8 * (&dbl_1001D110)[-(int)(v5 / 8)]
      + v7 * (&dbl_1001D150)[-(int)(v5 / 8)]
      + v6 * *(double *)((char *)&unk_1001D190 - v5)
      + v14 * (&dbl_1001D0D0)[v5 / 8]
      + v10 * (&dbl_1001D150)[v5 / 8];
  return ((v8 * (&dbl_1001D110)[-v11]
         + v7 * (&dbl_1001D150)[-v11]
         + v6 * *((double *)&unk_1001D190 - v11)
         + v14 * (&dbl_1001D0D0)[v11]
         + v10 * (&dbl_1001D150)[v11]
         + v9 * (&dbl_1001D110)[v11]
         - (v12 + v9 * (&dbl_1001D110)[v5 / 8]))
        * (v4 - (double)(unsigned int)(v11 - 1))
        + (v12 + v9 * (&dbl_1001D110)[v5 / 8]))
       * 8.0;
}

// ---- 10001af0 sub_10001AF0
double __cdecl sub_10001AF0(int a1, int a2, double a3)
{
  char frame_[8] __attribute__((aligned(8)));
#define v15 (*(int *)(frame_ + 0))
  int v3; // esi
  double i; // st7
  double v5; // st7
  unsigned int v6; // ecx
  double v7; // st6
  double v8; // st5
  double v9; // st4
  double v10; // st3
  double v11; // st2
  int v12; // eax
  double v13; // st1

  double v16; // [esp+14h] [ebp+Ch]

  v15 = (__int64)a3;
  v3 = v15 + a2;
  for ( i = a3 - (double)v15; i >= 1.0; ++v3 )
    i = i - 1.0;
  for ( ; i < 0.0; --v3 )
    i = i + 1.0;
  v5 = i * 8.0;
  v6 = 8 * (__int64)v5;
  v7 = (double)*(__int16 *)(a1 + 2 * v3 + 6);
  v8 = (double)*(__int16 *)(a1 + 2 * v3 + 4);
  v9 = (double)*(__int16 *)(a1 + 2 * v3 + 2);
  v10 = (double)*(__int16 *)(a1 + 2 * v3 - 2);
  v11 = (double)*(__int16 *)(a1 + 2 * v3 - 4);
  v16 = (double)*(__int16 *)(a1 + 2 * v3);
  v12 = (__int64)v5 + 1;
  v13 = v9 * (&dbl_1001D110)[-(int)(v6 / 8)]
      + v8 * (&dbl_1001D150)[-(int)(v6 / 8)]
      + v7 * *(double *)((char *)&unk_1001D190 - v6)
      + v16 * (&dbl_1001D0D0)[v6 / 8]
      + v11 * (&dbl_1001D150)[v6 / 8];
  return ((v9 * (&dbl_1001D110)[-v12]
         + v8 * (&dbl_1001D150)[-v12]
         + v7 * *((double *)&unk_1001D190 - v12)
         + v16 * (&dbl_1001D0D0)[v12]
         + v11 * (&dbl_1001D150)[v12]
         + v10 * (&dbl_1001D110)[v12]
         - (v13 + v10 * (&dbl_1001D110)[v6 / 8]))
        * (v5 - (double)(unsigned int)(v12 - 1))
        + (v13 + v10 * (&dbl_1001D110)[v6 / 8]))
       * 8.0;
}
#undef v15


// ---- 10001c80 sub_10001C80
int __cdecl sub_10001C80(int a1)
{
  dword_10022F28 = a1;
  return a1;
}

// ---- 10001c90 ENCGetChunkInfo
int ENCGetChunkInfo()
{
  return dword_10022F28 + 60;
}

// ---- 10001ca0 ENCSetChunkInfo
int __cdecl ENCSetChunkInfo(int a1, int a2, int a3)
{
  if ( a1 != 13 )
    return sub_10006F40(a1, a2, a3);
  memset((void *)(dword_10022F28 + 60), 0, 0x48u);
  return 0;
}

// ---- 10001ce0 ENCSetParam
char __cdecl ENCSetParam(int a1, int a2)
{
  int v2; // eax

  LOBYTE(v2) = a1;
  switch ( a1 )
  {
    case 0:
      *(_WORD *)(dword_10022F28 + 12) = a2;
      LOBYTE(v2) = a2;
      break;
    case 1:
      LOBYTE(v2) = dword_10022F28;
      *(_BYTE *)dword_10022F28 = a2;
      break;
    case 3:
      *(_BYTE *)(dword_10022F28 + 2) = a2 + 1;
      break;
    case 4:
      *(_DWORD *)(dword_10022F28 + 4) = a2;
      LOBYTE(v2) = a2;
      break;
    case 5:
      LOBYTE(v2) = dword_10022F28;
      *(_DWORD *)(dword_10022F28 + 8) = a2;
      break;
    case 6:
      *(_WORD *)(dword_10022F28 + 14) = a2;
      break;
    case 7:
      *(_BYTE *)(dword_10022F28 + 16) = a2;
      LOBYTE(v2) = a2;
      break;
    case 8:
      LOBYTE(v2) = dword_10022F28;
      *(_BYTE *)(dword_10022F28 + 17) = a2;
      break;
    case 9:
      *(_BYTE *)(dword_10022F28 + 18) = a2;
      break;
    case 10:
      *(_BYTE *)(dword_10022F28 + 19) = a2;
      LOBYTE(v2) = a2;
      break;
    case 11:
      LOBYTE(v2) = sub_10002440(a2);
      break;
    case 12:
      *(_DWORD *)(dword_10022F28 + 32) = a2;
      LOBYTE(v2) = a2;
      break;
    case 13:
      LOBYTE(v2) = dword_10022F28;
      *(_DWORD *)(dword_10022F28 + 36) = a2;
      break;
    case 14:
      *(_DWORD *)(dword_10022F28 + 40) = a2;
      break;
    case 15:
      *(_DWORD *)(dword_10022F28 + 44) = a2;
      LOBYTE(v2) = a2;
      break;
    case 16:
      LOBYTE(v2) = dword_10022F28;
      *(_DWORD *)(dword_10022F28 + 48) = a2;
      break;
    case 17:
      *(_WORD *)(dword_10022F28 + 52) = a2;
      break;
    case 18:
      *(_WORD *)(dword_10022F28 + 54) = a2;
      LOBYTE(v2) = a2;
      break;
    case 19:
      LOBYTE(v2) = dword_10022F28;
      *(_BYTE *)(dword_10022F28 + 3) = a2;
      break;
    case 20:
      LOBYTE(v2) = sub_100072A0(a2);
      break;
    case 21:
      LOBYTE(v2) = dword_10022F28;
      *(_WORD *)(dword_10022F28 + 24) = a2;
      break;
    case 22:
      *(_DWORD *)(dword_10022F28 + 20) = a2;
      break;
    case 23:
      v2 = sub_10002790();
      *(_DWORD *)v2 = a2;
      break;
    case 24:
      v2 = sub_10002790();
      *(_DWORD *)(v2 + 4) = a2;
      break;
    case 25:
      v2 = sub_10002790();
      *(_DWORD *)(v2 + 8) = a2;
      break;
    case 26:
      v2 = sub_10002790();
      *(_DWORD *)(v2 + 12) = a2;
      break;
    case 27:
      v2 = sub_10002790();
      *(_DWORD *)(v2 + 16) = a2;
      break;
    case 28:
      v2 = sub_10002790();
      *(_WORD *)(v2 + 20) = a2;
      break;
    case 29:
      v2 = sub_10002790();
      *(_WORD *)(v2 + 22) = a2;
      break;
    case 30:
      v2 = sub_10002790();
      *(_BYTE *)(dword_10022F28 + 27) = a2;
      *(_BYTE *)(v2 + 24) = a2;
      break;
    case 31:
      v2 = sub_10002790();
      *(_BYTE *)(v2 + 25) = a2;
      break;
    case 32:
      v2 = sub_10002790();
      *(_BYTE *)(v2 + 26) = a2;
      break;
    case 33:
      v2 = sub_10002790();
      *(_BYTE *)(v2 + 27) = a2;
      break;
    case 34:
      LOBYTE(v2) = sub_100052F0(a2);
      break;
    default:
      return v2;
  }
  return v2;
}

// ---- 10002210 ENCSetProgressor
int __cdecl ENCSetProgressor(int a1)
{
  dword_10022F38 = a1;
  return sub_1000D4D0(a1, 5, 90);
}

// ---- 10002230 sub_10002230
int (__cdecl *__cdecl sub_10002230(int a1))(int)
{
  int (__cdecl *result)(int); // eax

  result = dword_10022F38;
  if ( dword_10022F38 != nullptr )
    return (int (__cdecl *)(int))((int (*)())(uintptr_t)(unsigned)dword_10022F38)(a1);
  return result;
}

// ---- 10002250 ENCSetChunkAllocator
int __cdecl ENCSetChunkAllocator(int a1, int a2, int a3)
{
  dword_10022F2C = a1;
  dword_10022F30 = a2;
  dword_10022F34 = a3;
  return a1;
}

// ---- 10002270 sub_10002270
int __cdecl sub_10002270(int a1, int a2, int a3)
{
  if ( dword_10022F2C != nullptr )
    return ((int (*)())(uintptr_t)(unsigned)dword_10022F2C)(a1, a2, a3);
  else
    return 0;
}

// ---- 100022a0 sub_100022A0
int __cdecl sub_100022A0(int a1, int a2, int a3)
{
  if ( dword_10022F30 != nullptr )
    return ((int (*)())(uintptr_t)(unsigned)dword_10022F30)(a1, a2, a3);
  else
    return 0;
}

// ---- 10002300 sub_10002300
int sub_10002300()
{
  dword_10022F40 = 0;
  byte_10022F3C = 0;
  return 0;
}

// ---- 10002310 sub_10002310
int sub_10002310()
{
  int v0; // eax
  int v1; // eax

  if ( sub_10006E60(2) != 0 )
  {
    v0 = sub_10006CD0();
    sub_100022D0(2, v0);
  }
  v1 = sub_10006CD0();
  dword_10022F40 = sub_10002270(2, v1, 32);
  if ( dword_10022F40 == 0 )
    return -71;
  *(_BYTE *)dword_10022F40 = sub_10006CB0();
  *(_BYTE *)(dword_10022F40 + 1) = sub_10006CA0();
  *(_BYTE *)(dword_10022F40 + 2) = sub_10006D00();
  *(_BYTE *)(dword_10022F40 + 3) = sub_10002450();
  *(int *)(dword_10022F40 + 4) = sub_10006CE0();
  *(_WORD *)(dword_10022F40 + 8) = sub_10006DF0();
  *(_BYTE *)(dword_10022F40 + 10) = sub_10006E10();
  *(_BYTE *)(dword_10022F40 + 11) = sub_10006E20();
  *(_WORD *)(dword_10022F40 + 12) = 0;
  *(_BYTE *)(dword_10022F40 + 14) = sub_100024B0();
  *(_BYTE *)(dword_10022F40 + 15) = byte_10022F3C;
  *(int *)(dword_10022F40 + 16) = 16 * sub_10006D40();
  *(int *)(dword_10022F40 + 20) = 16 * sub_10006D60();
  *(int *)(dword_10022F40 + 24) = sub_10006E50();
  *(int *)(dword_10022F40 + 28) = sub_10006E00();
  sub_10006F40(2, dword_10022F40, 32);
  return 0;
}

// ---- 10002450 sub_10002450
int sub_10002450()
{
  int v0; // eax

  v0 = sub_10006CF0();
  if ( v0 > 32000 )
  {
    if ( v0 != 44100 )
    {
      if ( v0 == 48000 )
        return 0;
      if ( v0 == 96000 )
        return 6;
    }
  }
  else
  {
    switch ( v0 )
    {
      case 32000:
        return 2;
      case 11025:
        return 5;
      case 16000:
        return 4;
      case 22050:
        return 3;
      default:
        break;
    }
  }
  return 1;
}

// ---- 100024b0 sub_100024B0
int sub_100024B0()
{
  int v0; // ecx
  int result; // eax

  switch ( (_BYTE)sub_10006E40() )
  {
    case 2u:
      result = 8 * (sub_10006E30(0) & 0x1F);
      break;
    case 8u:
      result = (8 * (sub_10006E30(0) & 0x1F)) | 2;
      break;
    case 0x10u:
      result = (8 * (sub_10006E30(0) & 0x1F)) | 3;
      break;
    case 0x20u:
      result = (8 * (sub_10006E30(0) & 0x1F)) | 4;
      break;
    case 0x40u:
      result = (8 * (sub_10006E30(0) & 0x1F)) | 5;
      break;
    default:
      result = (8 * (sub_10006E30(v0) & 0x1F)) | 1;
      break;
  }
  return result;
}

// ---- 100025c0 sub_100025C0
int __cdecl sub_100025C0(int a1)
{
  int v1; // edi
  _DWORD *v3; // eax

  v1 = sub_10006D90();
  if ( v1 <= 0 )
    return -75;
  word_10022F4C = a1;
  dword_10022F44 = 2 * v1 + 12;
  if ( sub_10006ED0(3) != 0 )
    sub_100022D0(3, a1);
  v3 = (_DWORD *)sub_10002270(3, a1, dword_10022F44);
  dword_10022F48 = (int)v3;
  if ( v3 == nullptr )
    return -76;
  *v3 = 8;
  *(_DWORD *)(dword_10022F48 + 4) = v1;
  *(_WORD *)(dword_10022F48 + 8) = 0;
  *(_WORD *)(dword_10022F48 + 10) = 0;
  *(_WORD *)(dword_10022F48 + 12) = 0;
  return 0;
}

// ---- 10002690 sub_10002690
int sub_10002690()
{
  char frame_[8] __attribute__((aligned(8)));
#define v9 (*(int *)(frame_ + 0))
  int v1; // esi
  int v2; // eax
  int v3; // edi
  _DWORD *v4; // ebx
  int v5; // eax
  int v6; // esi
  int v7; // ecx
  int v8; // edx


  if ( dword_10022F48 == 0 )
    return -75;
  v1 = sub_10006C50();
  v2 = sub_10002A10();
  v3 = HIWORD(*(_DWORD *)(v2 + 8));
  v4 = (_DWORD *)(v2 + 8 + 2 * ((v1 + 1) & 0xFFFFFFFE) + 4);
  v5 = v1 * sub_10006C90();
  v6 = 0;
  if ( v3 > 0 )
  {
    v9 = 12;
    do
    {
      v7 = *v4 & 3;
      v8 = *v4 & 4;
      if ( (*v4 & 8) != 0 )
      {
        if ( v7 == 1 )
          *(_WORD *)(dword_10022F48 + 8) = v6;
        if ( v7 == 2 || v7 == 3 )
          *(_WORD *)(dword_10022F48 + 10) = v6;
      }
      if ( v8 != 0 )
      {
        *(_WORD *)(v9 + dword_10022F48) = v6;
        v9 += 2;
      }
      v4 += 3 * v5 + 2;
      ++v6;
    }
    while ( v6 < v3 );
  }
  sub_10006F40(3, dword_10022F48, dword_10022F44);
  sub_10006DA0(8);
  sub_10006D70(*(_WORD *)(dword_10022F48 + 8));
  sub_10006D80(*(_WORD *)(dword_10022F48 + 10));
  return 0;
}
#undef v9


// ---- 10002790 sub_10002790
int *sub_10002790()
{
  return &dword_10022F50;
}

// ---- 100027a0 sub_100027A0
int sub_100027A0()
{
  memset(&dword_10022F50, 0, 0x1Cu);
  return 0;
}

// ---- 100027c0 sub_100027C0
int sub_100027C0()
{
  int v0; // eax
  int v1; // eax
  int v2; // esi
  int v4; // eax

  if ( sub_10006E60(4) != 0 )
  {
    v0 = sub_10006CD0();
    sub_100022D0(4, v0);
  }
  v1 = sub_10006CD0();
  v2 = sub_10002270(4, v1, 28);
  if ( v2 == 0 )
    return -81;
  if ( dword_10022F54 == dword_10022F58 )
  {
    dword_10022F54 = 0;
    dword_10022F58 = sub_10006CE0() - 1;
  }
  if ( dword_10022F5C == dword_10022F60 )
  {
    v4 = sub_10006CE0();
    dword_10022F60 = 0;
    dword_10022F5C = v4 - 1;
  }
  *(int *)v2 = dword_10022F50;
  *(int *)(v2 + 4) = dword_10022F54;
  *(int *)(v2 + 8) = dword_10022F58;
  *(int *)(v2 + 12) = dword_10022F5C;
  *(int *)(v2 + 16) = dword_10022F60;
  *(_WORD *)(v2 + 20) = word_10022F64;
  *(_WORD *)(v2 + 22) = word_10022F66;
  *(_BYTE *)(v2 + 24) = byte_10022F68;
  *(_BYTE *)(v2 + 25) = byte_10022F69;
  *(_BYTE *)(v2 + 26) = byte_10022F6A;
  *(_BYTE *)(v2 + 27) = byte_10022F6B;
  sub_10006F40(4, v2, 28);
  return 0;
}

// ---- 100028c0 sub_100028C0
int __cdecl sub_100028C0(int a1)
{
  int v1; // eax
  int v3; // edi
  int v4; // esi
  int v5; // ebx
  int v6; // eax

  dword_10022F80 = 0;
  word_10022F88 = a1;
  dword_10022F70 = 1;
  v1 = sub_10006C50();
  dword_10022F6C = v1;
  if ( v1 <= 0 )
    return -5;
  if ( sub_10004E80(1, v1) == 0 )
    return -30;
  if ( sub_100041B0(1, dword_10022F6C) == 0 )
    return -50;
  v3 = sub_10002D90();
  if ( v3 <= 0 )
    return -10;
  v4 = sub_10004EC0();
  if ( v4 <= 0 )
    return -30;
  v5 = sub_10004230();
  if ( v5 <= 0 )
    return -50;
  dword_10022F74 = v3 + v5 + v4;
  v6 = sub_10002270(5, a1, v3 + v5 + v4);
  dword_10022F80 = v6;
  if ( v6 == 0 )
    return -86;
  sub_10006F40(5, v6, dword_10022F74);
  dword_10022F8C = dword_10022F80;
  dword_10022F90 = v3;
  dword_10022F94 = v3 + dword_10022F80;
  dword_10022F7C = v4;
  dword_10022F84 = v5;
  dword_10022F78 = v4 + v3 + dword_10022F80;
  return 0;
}

// ---- 10002a10 sub_10002A10
int sub_10002A10()
{
  return dword_10022F80 != 0 ? dword_10022F8C : 0;
}

// ---- 10002a30 sub_10002A30
int sub_10002A30()
{
  return dword_10022F80 != 0 ? dword_10022F94 : 0;
}

// ---- 10002a50 sub_10002A50
int sub_10002A50()
{
  return dword_10022F80 != 0 ? dword_10022F90 : 0;
}

// ---- 10002a70 sub_10002A70
int sub_10002A70()
{
  return dword_10022F80 != 0 ? dword_10022F7C : 0;
}

// ---- 10002a90 sub_10002A90
int sub_10002A90()
{
  char frame_[8] __attribute__((aligned(8)));
#define v15 (*(int *)(frame_ + 4))
  _DWORD *v0; // esi
  int v2; // edi
  int v3; // eax
  int v4; // edx
  _DWORD *v5; // esi
  int *v6; // esi
  int v7; // eax
  _WORD *v8; // ecx
  int v9; // ebp
  int v10; // eax
  int v11; // ebx
  _DWORD *v12; // edi
  _DWORD *v13; // esi
  _DWORD *v14; // esi


  v0 = (_DWORD *)dword_10022F8C;
  if ( dword_10022F8C < (unsigned int)dword_10022F80 )
    return -85;
  v2 = sub_10003620();
  if ( v2 == 0 )
    return -85;
  v3 = sub_100038E0();
  v4 = v3;
  v15 = v3;
  if ( v3 == 0 )
    return -85;
  *v0 = dword_10022F90;
  v5 = v0 + 1;
  *v5 = dword_10022F90 + dword_10022F7C;
  v6 = v5 + 2;
  *(v6 - 1) = (dword_10022F6C - dword_10022F70 + 1) | (8 * (dword_10022F70 | (8 * (dword_10022F6C | (v3 << 10)))));
  v7 = dword_10022F70 - 1;
  if ( dword_10022F70 - 1 < dword_10022F6C )
  {
    v8 = (_WORD *)(v2 + 2 * v7);
    do
    {
      v7 += 2;
      *v6++ = *v8 | (v8[1] << 16);
      v8 += 2;
    }
    while ( v7 < dword_10022F6C );
  }
  v9 = 0;
  if ( v4 <= 0 )
    return 0;
  while ( 1 )
  {
    v10 = sub_10003920(v9);
    if ( v10 == 0 )
      break;
    v6 += 2;
    *(v6 - 2) = *(_BYTE *)(v10 + 12)
              | (4
               * (*(_BYTE *)(v10 + 13)
                | (2
                 * (*(_BYTE *)(v10 + 14)
                  | ((*(_BYTE *)(v10 + 17) | (*(_WORD *)(v10 + 18) << 6)) << 7)))));
    *(v6 - 1) = *(_DWORD *)v10;
    v11 = dword_10022F70 - 1;
    if ( dword_10022F70 - 1 < dword_10022F6C )
    {
      v12 = (_DWORD *)(v10 + 8 * (3 * v11 + 3));
      do
      {
        *v6 = *(v12 - 1);
        v13 = v6 + 1;
        *v13++ = *v12;
        *v13 = v12[1];
        v6 = v13 + 1;
        if ( sub_10006D00() != 0 )
        {
          *v6 = v12[2];
          v14 = v6 + 1;
          *v14++ = v12[3];
          *v14 = v12[4];
          v6 = v14 + 1;
        }
        ++v11;
        v12 += 6;
      }
      while ( v11 < dword_10022F6C );
    }
    if ( ++v9 >= v15 )
      return 0;
  }
  return -1;
}
#undef v15


// ---- 10002c30 sub_10002C30
int sub_10002C30()
{
  int v0; // esi
  int v2; // eax
  int v3; // eax

  v0 = dword_10022F94;
  if ( dword_10022F94 < (unsigned int)dword_10022F80 )
    return -85;
  v2 = (char)sub_10006CA0() - 1;
  if ( v2 == 0 )
    return sub_10005070(v0) != 0 ? 0 : -85;
  v3 = v2 - 2;
  if ( v3 == 0 || v3 == 2 )
    return sub_10004F90(v0) != 0 ? 0 : -85;
  else
    return -3;
}

// ---- 10002c90 sub_10002C90
int sub_10002C90()
{
  if ( dword_10022F78 < (unsigned int)dword_10022F80 )
    return -85;
  if ( sub_10004330(dword_10022F78) != 0 )
    return sub_100044B0(dword_10022F78) != 0 ? 0 : -85;
  return -85;
}

// ---- 10002ce0 sub_10002CE0
int sub_10002CE0()
{
  dword_10022F9C = 0;
  dword_10022FA8 = 0;
  dword_10022FA0 = 0;
  dword_10022FA4 = 0;
  byte_10022F98 = 0;
  byte_10022FAC = sub_10006CC0();
  dword_10022FCC = 0;
  dword_10022FC0 = 0;
  dword_10022FC8 = 0;
  dword_10022FC4 = 0;
  return 0;
}

// ---- 10002d10 sub_10002D10
int sub_10002D10()
{
  byte_10022F98 = 0;
  sub_10002D30();
  sub_10002D70();
  sub_10003E10();
  dword_10022FC8 = 0;
  dword_10022FC4 = 0;
  return 0;
}

// ---- 10002d30 sub_10002D30
int sub_10002D30()
{
  int result; // eax

  if ( dword_10022FA8 != 0 )
  {
    sub_10005A20(dword_10022FA8);
    dword_10022FA8 = 0;
  }
  result = dword_10022FA4;
  if ( dword_10022FA4 != 0 )
  {
    result = sub_10005A20(dword_10022FA4);
    dword_10022FA4 = 0;
  }
  return result;
}

// ---- 10002d70 sub_10002D70
int sub_10002D70()
{
  int result; // eax

  result = dword_10022FA0;
  if ( dword_10022FA0 != 0 )
  {
    result = sub_10005A20(dword_10022FA0);
    dword_10022FA0 = 0;
  }
  return result;
}

// ---- 10002d90 sub_10002D90
int sub_10002D90()
{
  int result; // eax

  result = dword_10022F9C;
  if ( dword_10022F9C == 0 )
  {
    result = sub_10002DB0();
    dword_10022F9C = result;
  }
  return result;
}

// ---- 10002db0 sub_10002DB0
int sub_10002DB0()
{
  int v0; // esi
  int v1; // edi

  v0 = sub_10006C50();
  v1 = sub_100038E0();
  return ((v0 & 1) != 1 ? 0 : 2) + v1 * (12 * v0 * sub_10006C90() + 8) + 2 * v0 + 12;
}

// ---- 10002df0 sub_10002DF0
unsigned int sub_10002DF0()
{
  int v0; // eax
  int v1; // eax
  int v2; // esi
  int v4; // eax
  int v5; // [esp-8h] [ebp-Ch]
  int v6; // [esp-4h] [ebp-8h]

  v6 = sub_10006C90();
  v5 = sub_10006CE0();
  v0 = sub_10006CF0();
  sub_1000D520(v0, v5, v6);
  v1 = sub_10006E60(8);
  v2 = sub_1000D5F0(v1);
  if ( v2 >= 0 )
  {
    v4 = sub_1000D790();
    if ( v4 > 0 )
    {
      return v4 < 0x10000 ? 0 : 0xFFFFFFEE;
    }
    else
    {
      sub_1000D570();
      return -10;
    }
  }
  else
  {
    sub_1000D570();
    return v2 - 10;
  }
}

// ---- 10002e50 sub_10002E50
int sub_10002E50()
{
  _DWORD *i; // esi
  int v2; // eax
  int v3; // eax
  int v4; // [esp-10h] [ebp-10h]

  if ( sub_10003890() != 0 )
  {
    for ( i = (_DWORD *)sub_1000D5C0(0); i != nullptr; i = (_DWORD *)i[4] )
    {
      if ( sub_10003A20(i[1], i[2], *(char *)i, 0) == 0 )
        break;
    }
    v2 = sub_1000D790();
    sub_100038F0(v2 + 1);
    sub_1000D570();
    v4 = sub_10006CE0();
    v3 = sub_10006CE0();
    return sub_10003A20(v3, v4, 0, 0) != 0 ? 0 : -7;
  }
  else
  {
    sub_1000D570();
    return -7;
  }
}

// ---- 10002ed0 sub_10002ED0
int __cdecl sub_10002ED0(int a1, int a2)
{
  char frame_[16] __attribute__((aligned(8)));
#define v12 (*(char *)(frame_ + 3))
#define v14 (*(int *)(frame_ + 8))
  int *v2; // ebx
  int v3; // ebp
  char v4; // al
  int *v5; // esi
  int *v6; // edi
  int *v7; // edi
  int *v8; // eax
  int *v9; // edi
  int *v10; // eax

  int *v13; // [esp+14h] [ebp-Ch]

  int *v15; // [esp+1Ch] [ebp-4h]

  v2 = nullptr;
  v3 = 0;
  v14 = 0;
  v4 = (&byte_1001D1B8)[(char)sub_10006CC0()];
  v12 = v4;
  if ( v4 != byte_10022FAC )
  {
    sub_100040B0();
    sub_10004100();
    v4 = v12;
  }
  byte_10022FAC = v4;
  v5 = (int *)sub_10003920(0);
  v15 = v5;
  v13 = v5;
  v6 = v5;
  if ( v5 != nullptr )
  {
    while ( sub_10004050(v6) != 0 || *v6 < a1 || v6[2] >= v12 )
    {
      v6 = (int *)sub_10003970();
      if ( v6 == nullptr )
        goto LABEL_10;
    }
    v13 = v6;
    v3 = 1;
LABEL_10:
    v5 = v13;
  }
  sub_10003900(v5);
  if ( v6 == nullptr || *v6 == sub_10006CE0() )
    return 0;
  v7 = (int *)sub_10003970();
  if ( v7 != nullptr )
  {
    do
    {
      if ( sub_10004050(v7) == 0 )
      {
        if ( *v7 > a2 )
          break;
        if ( v7[2] < v12 )
        {
          ++v3;
          v15 = v7;
          if ( sub_10003FD0(v7) != 0 )
            ++v14;
        }
      }
      v7 = (int *)sub_10003970();
    }
    while ( v7 != nullptr );
    v5 = v13;
  }
  if ( v5 == nullptr )
    return 0;
  if ( v3 == 0 )
    return 0;
  sub_10002D30();
  v8 = (int *)sub_100059E0(4 * v3 + 4);
  dword_10022FA8 = (int)v8;
  if ( v8 == nullptr )
    return 0;
  *v8 = v3;
  v9 = v8 + 1;
  v10 = (int *)sub_100059E0(4 * v14 + 4);
  dword_10022FA4 = (int)v10;
  if ( v10 != nullptr )
  {
    *v10 = v14;
    v2 = v10 + 1;
  }
  sub_10003900(v5);
  do
  {
    if ( sub_10004050(v5) == 0 && v5[2] < v12 )
    {
      *v9++ = *v5;
      if ( v2 != nullptr && sub_10003FD0(v5) != 0 )
        *v2++ = *v5;
    }
    if ( v5 == v15 )
      break;
    v5 = (int *)sub_10003970();
  }
  while ( v5 != nullptr );
  return dword_10022FA8;
}
#undef v12
#undef v14


// ---- 100030a0 sub_100030A0
int sub_100030A0()
{
  return dword_10022FA8;
}

// ---- 100030c0 sub_100030C0
int __cdecl sub_100030C0(int *a1)
{
  int v1; // ebx
  int v2; // ebp
  int v3; // esi
  int v4; // eax

  v1 = sub_10006D40();
  v2 = sub_10006D60();
  v3 = 16 * *a1;
  v4 = sub_10004070(a1);
  if ( v4 == 1 )
  {
    if ( *a1 == v1 )
      v3 += 16;
  }
  else if ( v4 > 1 && v4 <= 3 && *a1 == v2 )
  {
    return v3 - 16;
  }
  return v3;
}

// ---- 10003110 sub_10003110
int __cdecl sub_10003110(int a1)
{
  int v1; // ebp
  int v2; // eax
  int result; // eax
  int *v4; // edi
  int v5; // esi
  int *i; // ebx
  int *v7; // edi
  int v8; // eax
  int *v9; // edi

  v1 = 0;
  if ( dword_10022FA8 != 0 )
    sub_10002D30();
  v2 = sub_100038E0();
  result = sub_100059E0(8 * v2 + 4);
  dword_10022FA8 = result;
  if ( result != 0 )
  {
    v4 = (int *)(result + 4);
    v5 = sub_10003920(0);
    if ( a1 != 0 )
    {
      if ( sub_10002DF0() != 0 )
        return 0;
      for ( i = (int *)sub_1000D5C0(0); v5 != 0; v5 = sub_10003970() )
      {
        if ( sub_10004030(v5) == 0 || *(_BYTE *)(v5 + 12) == 0 && *(_BYTE *)(v5 + 15) == 0 )
        {
          *v4 = *(int *)v5;
          v7 = v4 + 1;
          if ( i == nullptr )
            goto LABEL_15;
          v8 = *(int *)v5;
          while ( v8 > i[1] )
          {
            i = (int *)i[4];
            if ( i == nullptr )
              goto LABEL_15;
          }
          if ( v8 == i[1] )
            *v7 = i[2];
          else
LABEL_15:
            *v7 = *(int *)(v5 + 4);
          v4 = v7 + 1;
          ++v1;
        }
      }
      sub_1000D570();
    }
    else
    {
      if ( v5 == 0 )
      {
LABEL_29:
        *(int *)dword_10022FA8 = v1;
        return dword_10022FA8;
      }
      do
      {
        if ( sub_10004030(v5) == 0 || *(_BYTE *)(v5 + 12) == 0 && *(_BYTE *)(v5 + 15) == 0 )
        {
          *v4 = *(int *)v5;
          v9 = v4 + 1;
          *v9 = *(int *)(v5 + 4);
          v4 = v9 + 1;
          ++v1;
        }
        v5 = sub_10003970();
      }
      while ( v5 != 0 );
    }
    if ( v1 == 1 )
    {
      *v4 = sub_10006CE0();
      v4[1] = sub_10006CE0();
      v1 = 2;
    }
    goto LABEL_29;
  }
  return result;
}

// ---- 10003250 sub_10003250
int sub_10003250()
{
  int v0; // esi
  int result; // eax
  int v2; // ebx
  int *v3; // edi
  int *v4; // esi

  v0 = sub_100038E0();
  if ( dword_10022FA8 != 0 )
    sub_10002D30();
  result = sub_100059E0(4 * v0 + 4);
  dword_10022FA8 = result;
  if ( result != 0 )
  {
    v2 = 0;
    v3 = (int *)(result + 4);
    v4 = (int *)sub_10003920(0);
    if ( v4 != nullptr )
    {
      do
      {
        if ( sub_10003FA0(v4) != 0 )
        {
          *v3++ = sub_100030C0(v4);
          ++v2;
        }
        v4 = (int *)sub_10003970();
      }
      while ( v4 != nullptr );
      if ( v2 == 1 )
      {
        *v3 = 16 * sub_10006CE0();
        v2 = 2;
      }
    }
    *(int *)dword_10022FA8 = v2;
    return dword_10022FA8;
  }
  return result;
}

// ---- 10003620 sub_10003620
void *sub_10003620()
{
  return &unk_10022FB0;
}

// ---- 10003630 sub_10003630
int sub_10003630()
{
  int v0; // esi
  int v1; // eax
  int v2; // eax
  int v3; // esi
  int v5; // [esp-8h] [ebp-Ch]
  int v6; // [esp-8h] [ebp-Ch]

  v0 = 2;
  if ( sub_10006D20() == 2 )
    v0 = 3;
  v5 = sub_10006DC0();
  v1 = sub_10006D40();
  sub_10003A90(v1, 1, v5, 1);
  v6 = sub_10006DE0();
  v2 = sub_10006D60();
  sub_10003A90(v2, v0, v6, 1);
  sub_10002D30();
  sub_100036C0();
  sub_10003730();
  v3 = sub_10003780();
  if ( byte_10022FBE != 0 && v3 > sub_10006CE0() / 3308 )
    return -1;
  else
    return v3;
}

// ---- 100036c0 sub_100036C0
int sub_100036C0()
{
  BOOL v0; // edi
  int v1; // ebp
  int result; // eax
  int i; // esi

  v0 = false;
  v1 = (&byte_1001D1B8)[(char)sub_10006CC0()];
  result = sub_10003920(0);
  for ( i = result; result != 0; i = result )
  {
    if ( *(_BYTE *)(i + 12) == 0 && *(_BYTE *)(i + 16) != 2 && *(int *)(i + 8) >= v1 )
      *(_BYTE *)(i + 16) = 2;
    if ( v0 )
      *(_BYTE *)(i + 16) = 2;
    else
      v0 = *(int *)i >= sub_10006CE0();
    result = sub_10003970();
  }
  return result;
}

// ---- 10003730 sub_10003730
int sub_10003730()
{
  int v0; // ebx
  int v1; // esi
  int v2; // edi

  v0 = 0;
  v1 = sub_10003920(0);
  while ( v1 != 0 )
  {
    if ( sub_10004050(v1) != 0 )
    {
      v2 = *(int *)(v1 + 188);
      sub_10003EB0(v1);
      v1 = v2;
    }
    else
    {
      v1 = *(int *)(v1 + 188);
      ++v0;
    }
  }
  return sub_100038F0(v0);
}

// ---- 10003780 sub_10003780
int sub_10003780()
{
  int v0; // esi
  int result; // eax

  v0 = 0;
  result = sub_10003920(0);
  if ( result != 0 )
  {
    do
    {
      if ( *(_BYTE *)(result + 13) != 0 )
        ++v0;
      result = *(int *)(result + 188);
    }
    while ( result != 0 );
    return v0;
  }
  return result;
}

// ---- 100037b0 sub_100037B0
int __cdecl sub_100037B0(int *a1)
{
  int result; // eax
  int *v2; // esi
  int v3; // esi
  int *v4; // edx
  int *v5; // ecx
  int i; // ebx
  int v7; // ebp
  int *v8; // edi
  int v9; // esi
  int *v10; // ecx

  result = sub_10003920(0);
  v2 = (int *)result;
  if ( result != 0 )
  {
    do
    {
      *v2 = sub_100030C0(v2);
      v2 = (int *)v2[47];
    }
    while ( v2 != nullptr );
    if ( a1 != nullptr )
    {
      v3 = *a1;
      result = sub_100059E0(4 * *a1);
      if ( result != 0 )
      {
        v4 = (int *)result;
        if ( v3 > 0 )
        {
          v5 = a1 + 1;
          for ( i = v3; i != 0; --i )
          {
            v7 = *v5++;
            *v4++ = v7;
          }
        }
        v8 = a1 + 2;
        v9 = v3 - 1;
        v10 = (int *)(result + 4);
        if ( v9 > 0 )
        {
          do
          {
            if ( *(v10 - 1) < *v10 )
            {
              *v8++ = *v10++;
            }
            else
            {
              ++v10;
              --*(int *)dword_10022FA8;
            }
            --v9;
          }
          while ( v9 != 0 );
        }
        sub_10005A20(result);
        return 1;
      }
    }
    else
    {
      return 1;
    }
  }
  return result;
}

// ---- 10003890 sub_10003890
int sub_10003890()
{
  int v0; // eax

  if ( dword_10022FC4 != 0 )
    sub_10003E10();
  v0 = sub_10003910();
  dword_10022FC4 = v0;
  if ( v0 == 0 )
    return 0;
  *(_BYTE *)(v0 + 13) = 1;
  return 1;
}

// ---- 100038e0 sub_100038E0
int sub_100038E0()
{
  return dword_10022FCC;
}

// ---- 100038f0 sub_100038F0
int __cdecl sub_100038F0(int a1)
{
  dword_10022FCC = a1;
  return a1;
}

// ---- 10003900 sub_10003900
int __cdecl sub_10003900(int a1)
{
  dword_10022FC8 = a1;
  return a1;
}

// ---- 10003910 sub_10003910
int sub_10003910()
{
  return sub_10005A00(1, 196);
}

// ---- 10003920 sub_10003920
int __cdecl sub_10003920(int a1)
{
  int v1; // ecx
  int result; // eax

  if ( dword_10022FC4 != 0 && *(int *)(dword_10022FC4 + 188) != 0 )
  {
    v1 = 0;
    dword_10022FC0 = 0;
    result = *(int *)(dword_10022FC4 + 188);
    if ( a1 == 0 )
    {
LABEL_6:
      dword_10022FC0 = a1;
      dword_10022FC8 = result;
      return result;
    }
    while ( 1 )
    {
      dword_10022FC0 = ++v1;
      result = *(int *)(result + 188);
      if ( result == 0 )
        break;
      if ( v1 == a1 )
        goto LABEL_6;
    }
  }
  return 0;
}

// ---- 10003970 sub_10003970
int sub_10003970()
{
  int result; // eax

  result = dword_10022FC8;
  if ( dword_10022FC8 != 0 )
  {
    if ( *(int *)(dword_10022FC8 + 188) != 0 )
    {
      ++dword_10022FC0;
      result = *(int *)(dword_10022FC8 + 188);
      dword_10022FC8 = result;
    }
    else
    {
      return 0;
    }
  }
  return result;
}

// ---- 10003a20 sub_10003A20
int __cdecl sub_10003A20(int a1, int a2, int a3, char a4)
{
  int v4; // esi
  int result; // eax
  int i; // eax

  v4 = dword_10022FC4;
  if ( dword_10022FC4 == 0 )
    return 0;
  for ( i = *(int *)(dword_10022FC4 + 188); i != 0; i = *(int *)(i + 188) )
    v4 = i;
  result = sub_10003910();
  if ( result != 0 )
  {
    *(int *)result = a1;
    *(int *)(result + 4) = a2;
    *(int *)(result + 8) = a3;
    *(_BYTE *)(result + 16) = a4;
    *(_BYTE *)(result + 12) = 0;
    *(_BYTE *)(result + 13) = 1;
    *(_BYTE *)(result + 14) = 0;
    *(int *)(result + 192) = v4;
    *(int *)(result + 188) = 0;
    *(int *)(v4 + 188) = result;
  }
  return result;
}

// ---- 10003a90 sub_10003A90
int __cdecl sub_10003A90(int a1, int a2, int a3, int a4)
{
  int result; // eax
  char v5; // bl
  int v6; // ecx

  if ( dword_10022FC4 == 0 )
    return 0;
  result = *(_DWORD *)(dword_10022FC4 + 188);
  if ( a2 == 1 )
  {
    v5 = a4;
    v6 = a4 != 0 ? 1 : 17;
    goto LABEL_7;
  }
  if ( (a2 & 2) != 0 )
  {
    v5 = a4;
    v6 = 21 - (a4 != 0);
LABEL_7:
    if ( result == 0 )
      return sub_10003B50(a1, a2, a3, v5, result);
    while ( 1 )
    {
      if ( *(_DWORD *)result >= a1 )
      {
        if ( *(_DWORD *)result != a1 )
          return sub_10003B50(a1, a2, a3, v5, result);
        switch ( v6 )
        {
          case 1:
LABEL_20:
            if ( *(_BYTE *)(result + 12) == 0 )
            {
              *(_BYTE *)(result + 14) = v5;
              *(_BYTE *)(result + 12) = a2;
              return result;
            }
            return sub_10003B50(a1, a2, a3, v5, result);
          case 20:
            if ( (*(_BYTE *)(result + 12) & 2) == 0 )
              goto LABEL_20;
            break;
          case 17:
            if ( *(_DWORD *)result != 0 )
              return sub_10003B50(a1, a2, a3, v5, result);
            break;
          case 21:
            return sub_10003B50(a1, a2, a3, v5, result);
          default:
            break;
        }
      }
      result = *(_DWORD *)(result + 188);
      if ( result == 0 )
        return sub_10003B50(a1, a2, a3, v5, result);
    }
  }
  return dword_10022FC4;
}

// ---- 10003e10 sub_10003E10
int sub_10003E10()
{
  int result; // eax
  int *v1; // esi

  result = dword_10022FC4;
  if ( dword_10022FC4 != 0 )
  {
    v1 = (int *)(dword_10022FC4 + 188);
    do
      sub_10003E50();
    while ( *v1 != 0 );
    result = dword_10022FC4;
    if ( dword_10022FC4 != 0 )
      result = sub_10005A20(dword_10022FC4);
    dword_10022FC4 = 0;
  }
  return result;
}

// ---- 10003e50 sub_10003E50
int sub_10003E50()
{
  int result; // eax
  int v1; // ecx

  result = dword_10022FC4;
  if ( dword_10022FC4 != 0 )
  {
    result = *(int *)(dword_10022FC4 + 188);
    if ( result != 0 )
    {
      v1 = *(int *)(result + 188);
      if ( v1 != 0 )
      {
        *(int *)(*(int *)(result + 192) + 188) = v1;
        *(int *)(*(int *)(result + 188) + 192) = *(int *)(result + 192);
      }
      else
      {
        *(int *)(*(int *)(result + 192) + 188) = 0;
      }
      return sub_10005A20(result);
    }
  }
  return result;
}

// ---- 10003eb0 sub_10003EB0
int __cdecl sub_10003EB0(int a1)
{
  int result; // eax
  int v2; // ecx

  result = a1;
  if ( a1 != 0 )
  {
    v2 = *(int *)(a1 + 188);
    if ( v2 != 0 )
    {
      *(int *)(*(int *)(a1 + 192) + 188) = v2;
      *(int *)(*(int *)(a1 + 188) + 192) = *(int *)(a1 + 192);
    }
    else
    {
      *(int *)(*(int *)(a1 + 192) + 188) = 0;
    }
    sub_10005A20(a1);
    return 1;
  }
  return result;
}

// ---- 10003fa0 sub_10003FA0
BOOL __cdecl sub_10003FA0(_BYTE *a1)
{
  if ( a1 == nullptr )
    return false;
  if ( a1[16] == 0 )
    return true;
  return a1[12] == 0 && a1[15] == 0;
}

// ---- 10003fd0 sub_10003FD0
BOOL __cdecl sub_10003FD0(int a1)
{
  BOOL result; // eax

  result = a1;
  if ( a1 != 0 )
    return *(_BYTE *)(a1 + 15) == 1;
  return result;
}

// ---- 10004030 sub_10004030
BOOL __cdecl sub_10004030(int a1)
{
  BOOL result; // eax

  result = a1;
  if ( a1 != 0 )
    return *(_BYTE *)(a1 + 16) == 1;
  return result;
}

// ---- 10004050 sub_10004050
BOOL __cdecl sub_10004050(int a1)
{
  BOOL result; // eax

  result = a1;
  if ( a1 != 0 )
    return *(_BYTE *)(a1 + 16) == 2;
  return result;
}

// ---- 10004070 sub_10004070
int __cdecl sub_10004070(int a1)
{
  if ( a1 == 0 || *(_BYTE *)(a1 + 14) != 0 )
    return 0;
  else
    return *(_BYTE *)(a1 + 12);
}

// ---- 100040b0 sub_100040B0
int sub_100040B0()
{
  int v1; // eax
  int v2; // esi

  if ( dword_10022FC4 == 0 )
    return 0;
  v1 = *(int *)(dword_10022FC4 + 188);
  if ( v1 != 0 )
  {
    while ( 1 )
    {
      v2 = *(int *)(v1 + 188);
      if ( *(_BYTE *)(v1 + 16) == 1 && *(_BYTE *)(v1 + 12) == 0 && sub_10003EB0(v1) == 0 )
        break;
      v1 = v2;
      if ( v2 == 0 )
        return 1;
    }
    return 0;
  }
  return 1;
}

// ---- 10004100 sub_10004100
int sub_10004100()
{
  int result; // eax
  int i; // esi

  result = dword_10022FC4;
  if ( dword_10022FC4 != 0 )
  {
    for ( i = *(int *)(dword_10022FC4 + 188); i != 0; i = *(int *)(i + 188) )
    {
      result = sub_10004050(i);
      if ( result != 0 )
        *(_BYTE *)(i + 16) = 0;
    }
  }
  return result;
}

// ---- 10004150 sub_10004150
int sub_10004150()
{
  int result; // eax

  result = dword_10065CB0;
  if ( dword_10065CB0 != 0 )
    return *(int *)(dword_10065CB0 + 12);
  return result;
}

// ---- 10004160 sub_10004160
int __cdecl sub_10004160(int a1, int a2, int a3)
{
  return sub_1000DAC0(a2, a3, a1 + 1);
}

// ---- 100041b0 sub_100041B0
BOOL __cdecl sub_100041B0(int a1, int a2)
{
  int *v2; // eax
  int i; // ecx

  if ( a1 <= 0 || a2 > 7 )
    return false;
  dword_10023050 = (char)sub_10006CA0();
  dword_10022FDC = sub_10006C90();
  dword_10022FD4 = a1 - 1;
  dword_10022FD0 = a2;
  dword_10022FD8 = 0;
  v2 = (int *)&unk_10022FE4;
  do
  {
    for ( i = 7; i != 0; --i )
    {
      *(v2 - 1) = 0;
      *v2 = 0;
      v2 += 2;
    }
  }
  while ( (int)v2 < (int)&dword_10023054 );
  return ((int (__cdecl *)(_DWORD, _DWORD, _DWORD))funcs_10004215[dword_10023050])(0, 0, 0) != 0;
}

// ---- 10004230 sub_10004230
int sub_10004230()
{
  int result; // eax

  result = dword_10022FD8;
  if ( dword_10022FD8 == 0 )
  {
    result = sub_10004250();
    dword_10022FD8 = result;
  }
  return result;
}

// ---- 10004250 sub_10004250
int sub_10004250()
{
  int v0; // ebx
  int v1; // ebp
  int v2; // eax
  int *v3; // esi
  int v4; // edi
  int v5; // eax
  int *v6; // esi
  char *v8; // [esp+8h] [ebp-4h]

  v0 = 0;
  v1 = 0;
  if ( dword_10022FDC <= 0 )
    return 0;
  v2 = dword_10022FD0;
  v3 = &unk_10022FE0;
  v4 = dword_10022FD4;
  v8 = (char *)&unk_10022FE0;
  do
  {
    if ( v4 < v2 )
    {
      do
      {
        v5 = sub_100042D0(v1, v4);
        *v3 = v5;
        v6 = v3 + 1;
        *v6 = v0;
        v3 = v6 + 1;
        v0 += 4 * v5 + 4;
        v2 = dword_10022FD0;
        ++v4;
      }
      while ( v4 < dword_10022FD0 );
      v4 = dword_10022FD4;
    }
    ++v1;
    v3 = v8 + 56;
    v8 += 56;
  }
  while ( v1 < dword_10022FDC );
  return v0;
}

// ---- 100042d0 sub_100042D0
int __cdecl sub_100042D0(int a1, int a2)
{
  int v2; // esi
  int v3; // edi
  int v4; // eax
  int v5; // edx
  int i; // ecx

  v2 = 0;
  v3 = 0;
  v4 = ((int (__cdecl *)(int, int, int))funcs_10004215[dword_10023050])(a1, a2, 0);
  if ( v4 == 0 )
    return 0;
  do
  {
    v5 = *(int *)(v4 + 4);
    ++v2;
    for ( i = v5 - v3; i > 0xFFFF; ++v2 )
      i -= 0xFFFF;
    v4 = *(int *)(v4 + 12);
    v3 = v5;
  }
  while ( v4 != 0 );
  if ( v2 != 0 )
    return v2 + 1;
  else
    return 0;
}

// ---- 10004330 sub_10004330
int __cdecl sub_10004330(_DWORD *a1)
{
  char frame_[24] __attribute__((aligned(8)));
#define v15 (*(int *)(frame_ + 4))
#define v16 (*(int *)(frame_ + 8))
#define v17 (*(int *)(frame_ + 12))
#define v18 (*(int *)(frame_ + 16))
#define v19 (*(int *)(frame_ + 20))
  _DWORD *v1; // esi
  int v2; // ebp
  int v4; // edi
  int v5; // eax
  char *v6; // ebx
  int v7; // ecx
  int v8; // eax
  int v9; // ebp
  __int16 v10; // di
  unsigned int v11; // edx
  _WORD *v12; // esi
  _WORD *v13; // esi
  _WORD *v14; // esi





  _DWORD *v20; // [esp+28h] [ebp+4h]

  v1 = a1;
  v2 = 0;
  if ( a1 == nullptr )
    return 0;
  v18 = 0;
  v19 = (&dword_10020030)[dword_10023050];
  if ( dword_10022FDC > 0 )
  {
    v4 = dword_10022FD4;
    v5 = dword_10022FD0;
    v15 = 0;
    do
    {
      v17 = v4;
      if ( v4 < v5 )
      {
        v20 = (_DWORD *)((char *)&unk_10022FE0 + 8 * v4 + 8 * v15);
        do
        {
          *v1++ = *v20;
          v6 = (char *)((int (__cdecl *)(int, int, _DWORD))funcs_10004215[dword_10023050])(v2, v4, 0);
          if ( v6 != nullptr )
          {
            v7 = 0;
            do
            {
              v16 = *((_DWORD *)v6 + 1);
              v8 = v16;
              v9 = v16 - v7;
              v10 = *v6 | (_WORD)(8 * ((v6[1] << 6) | (*((_WORD *)v6 + 1) >> v19)));
              if ( v16 - v7 > 0xFFFF )
              {
                v11 = (v9 - 1) / 0xFFFFu;
                LOWORD(v9) = v11 + v9;
                do
                {
                  *(_WORD *)v1 = -1;
                  v12 = (_WORD *)v1 + 1;
                  *v12 = v10;
                  v1 = v12 + 1;
                  --v11;
                }
                while ( v11 != 0 );
                v8 = v16;
              }
              *(_WORD *)v1 = v9;
              v13 = (_WORD *)v1 + 1;
              v7 = v8;
              *v13 = v10;
              v6 = ((char *)(uintptr_t)((unsigned *)(v6))[3]);
              v1 = v13 + 1;
            }
            while ( v6 != nullptr );
            if ( v16 != 16 * sub_10006CE0(v8) )
              return 0;
            v4 = v17;
            v2 = v18;
            *(_WORD *)v1 = 256;
            v14 = (_WORD *)v1 + 1;
            *v14 = 1;
            v1 = v14 + 1;
          }
          v5 = dword_10022FD0;
          v17 = ++v4;
          v20 += 2;
        }
        while ( v4 < dword_10022FD0 );
        v4 = dword_10022FD4;
      }
      v18 = ++v2;
      v15 += 7;
    }
    while ( v2 < dword_10022FDC );
  }
  return 1;
}
#undef v15
#undef v16
#undef v17
#undef v18
#undef v19


// ---- 100044b0 sub_100044B0
int __cdecl sub_100044B0(_WORD *a1)
{
  char frame_[24] __attribute__((aligned(8)));
#define v12 (*(int *)(frame_ + 4))
#define v14 (*(int *)(frame_ + 12))
#define v15 (*(int *)(frame_ + 16))
#define v16 (*(int *)(frame_ + 20))
  int v1; // ebp
  int v2; // ebx
  unsigned int *v3; // esi
  int *v4; // eax
  int v5; // edi
  int v6; // ecx
  int v7; // ecx
  unsigned int v8; // edx
  int v9; // eax
  int *v10; // eax

  int *v13; // [esp+10h] [ebp-10h]




  v1 = 0;
  v15 = 0;
  v12 = sub_10002A50();
  v2 = sub_10002A70() + v12;
  v3 = (unsigned int *)sub_10003920(0);
  v4 = (int *)sub_10002A30();
  if ( v3 != nullptr && v4 != nullptr && a1 != nullptr )
  {
    if ( dword_10022FDC <= 0 )
      return 1;
    while ( 1 )
    {
      v5 = dword_10022FD4;
      if ( dword_10022FD4 < dword_10022FD0 )
        break;
LABEL_23:
      if ( ++v1 >= dword_10022FDC )
        return 1;
    }
    while ( 1 )
    {
      v6 = (_WORD)*v4;
      v12 += 4;
      ++v4;
      v2 += 4;
      v14 = v6;
      v16 = *(_DWORD *)a1;
      v13 = v4;
      a1 += 2;
      if ( v6 != 0 )
      {
        if ( v5 != 1 )
        {
          sub_100038E0();
          v8 = 0;
          if ( v16 == 0 )
          {
LABEL_21:
            v3 = (unsigned int *)sub_10003920(0);
            v12 += 12;
            v4 = v13;
            goto LABEL_22;
          }
          while ( 2 )
          {
            v8 += *a1;
            for ( a1 += 2; v3 != nullptr; v3 = (unsigned int *)v3[47] )
            {
              if ( v8 <= *v3 )
                break;
              v9 = 3 * (v1 + 2 * v5);
              v3[v9 + 5] = v12;
              v3[6 * v5 + 6 + 3 * v1] = v2;
              v3[v9 + 7] = v8 - *v3;
            }
            v10 = v13;
            if ( v14 != 0 && v8 > v13[2] )
            {
              *v13 = v2;
              v10 = v13 + 3;
              v13 += 3;
              --v14;
              v15 = 1;
LABEL_17:
              if ( v3 != nullptr && *v3 >= v10[2] )
              {
                v15 = 0;
                v12 += 12;
              }
            }
            else if ( v15 != 0 )
            {
              goto LABEL_17;
            }
            v2 += 4;
            if ( --v16 == 0 )
              goto LABEL_21;
            continue;
          }
        }
        v7 = 12 * v6;
        v4 = (int *)((char *)v4 + v7);
        v12 += v7;
      }
LABEL_22:
      if ( ++v5 >= dword_10022FD0 )
        goto LABEL_23;
    }
  }
  return 0;
}
#undef v12
#undef v14
#undef v15
#undef v16


// ---- 10004e80 sub_10004E80
int __cdecl sub_10004E80(int a1, int a2)
{
  if ( a1 <= 0 || a2 > 7 )
    return 0;
  dword_10023058 = a1 - 1;
  dword_10023054 = a2;
  dword_1002305C = 0;
  memset(&dword_10023060, 0, 0x1Cu);
  return 1;
}

// ---- 10004ec0 sub_10004EC0
int sub_10004EC0()
{
  int result; // eax

  result = dword_1002305C;
  if ( dword_1002305C == 0 )
  {
    result = sub_10004EE0();
    dword_1002305C = result;
  }
  return result;
}

// ---- 10004ee0 sub_10004EE0
int sub_10004EE0()
{
  int v0; // edi
  int v1; // eax
  int v2; // eax
  int v3; // esi
  int v4; // eax
  int *v5; // eax
  int v6; // edx

  v0 = 0;
  v1 = (char)sub_10006CA0() - 1;
  if ( v1 != 0 )
  {
    v2 = v1 - 2;
    if ( v2 != 0 && v2 != 2 )
      return 0;
    v3 = dword_10023058;
    if ( dword_10023058 >= dword_10023054 )
      return v0 * sub_10006C90();
    do
    {
      v4 = sub_10010570(v3);
      if ( v4 != 0 )
        ++v4;
      if ( v3 == 1 )
        v4 = (&dword_10023060)[0];
      (&dword_10023060)[v3++] = v4;
      v0 += 12 * v4 + 4;
    }
    while ( v3 < dword_10023054 );
LABEL_14:
    if ( v0 < 0 )
      return 0;
    goto LABEL_15;
  }
  v5 = (int *)sub_100030A0();
  if ( v5 == nullptr )
    return 0;
  v4 = *v5;
  if ( dword_10023058 < dword_10023054 )
  {
    v6 = dword_10023054 - dword_10023058;
    memset32(&(&dword_10023060)[dword_10023058], v4, dword_10023054 - dword_10023058);
    v0 = v6 * (12 * v4 + 4);
    goto LABEL_14;
  }
LABEL_15:
  if ( v4 >= 0 )
    return v0 * sub_10006C90();
  return 0;
}

// ---- 10004f90 sub_10004F90
int __cdecl sub_10004F90(int *a1)
{
  int v1; // ecx
  int *v2; // ebp
  int *v4; // esi
  int v5; // eax
  int v6; // edi
  int i; // ebx
  int v8; // eax
  int *v9; // esi
  int *v10; // esi
  int v11; // eax
  int v12; // edx

  v2 = a1;
  if ( a1 == nullptr )
    return 0;
  v4 = a1;
  v5 = sub_10006CE0(v1);
  v6 = dword_10023058;
  for ( i = 16 * v5; v6 < dword_10023054; ++v6 )
  {
    v8 = sub_10010450(v6, 0);
    if ( v6 == 1 )
      v8 = sub_10010450(0, 0);
    *v4 = (&dword_10023060)[v6];
    for ( ++v4; v8 != 0; v4 = v9 + 1 )
    {
      *v4 = 0;
      v9 = v4 + 1;
      *v9++ = *(_BYTE *)(v8 + 1);
      *v9 = 16 * *(int *)(v8 + 4);
      v8 = *(int *)(v8 + 16);
    }
    if ( (&dword_10023060)[v6] != 0 )
    {
      *v4 = 0;
      v10 = v4 + 1;
      *v10++ = 1;
      *v10 = i;
      v4 = v10 + 1;
    }
  }
  if ( sub_10006D00() != 0 )
  {
    v11 = dword_1002305C >> 3;
    if ( dword_1002305C >> 3 > 0 )
    {
      do
      {
        v12 = *v2++;
        *v4++ = v12;
        --v11;
      }
      while ( v11 != 0 );
    }
  }
  return 1;
}

// ---- 10005070 sub_10005070
int __cdecl sub_10005070(int *a1)
{
  int *v1; // ebp
  int result; // eax
  int *v3; // esi
  int v4; // edx
  int v5; // eax
  int v6; // ebx
  int *v7; // edi
  int v8; // ecx
  int *v9; // esi
  int v10; // eax
  int v11; // edx

  v1 = a1;
  if ( a1 == nullptr )
    return 0;
  v3 = a1;
  result = sub_100030A0();
  if ( result != 0 )
  {
    v4 = *(int *)result;
    v5 = result + 4;
    v6 = dword_10023058;
    if ( dword_10023058 < dword_10023054 )
    {
      v7 = &(&dword_10023060)[dword_10023058];
      do
      {
        *v3++ = *v7;
        if ( v4 > 0 )
        {
          v8 = v4;
          v4 = 0;
          do
          {
            *v3 = 0;
            v9 = v3 + 1;
            v5 += 4;
            *v9++ = 1;
            *v9 = *(int *)(v5 - 4);
            v3 = v9 + 1;
            --v8;
          }
          while ( v8 != 0 );
          v1 = a1;
        }
        ++v6;
        ++v7;
      }
      while ( v6 < dword_10023054 );
    }
    if ( sub_10006D00() != 0 )
    {
      v10 = dword_1002305C >> 3;
      if ( dword_1002305C >> 3 > 0 )
      {
        do
        {
          v11 = *v1++;
          *v3++ = v11;
          --v10;
        }
        while ( v10 != 0 );
      }
    }
    return 1;
  }
  return result;
}

// ---- 10005120 sub_10005120
void sub_10005120()
{
  dword_1002307C = 0;
  dword_10023080 = 1;
}

// ---- 10005140 sub_10005140
int sub_10005140()
{
  int v0; // eax
  int v1; // eax
  int v3; // esi
  int v4; // eax
  int v5; // ecx
  int v6; // eax
  int v7; // eax
  int v8; // esi
  int v9; // eax
  int v10; // eax
  int v11; // ecx
  unsigned int v12; // esi
  unsigned int v13; // ecx
  int i; // eax

  if ( sub_10006E60(0) != 0 )
  {
    v0 = sub_10006CD0();
    sub_100022D0(0, v0);
  }
  v1 = sub_10006CD0();
  dword_1002307C = sub_10002270(0, v1, 44);
  if ( dword_1002307C == 0 )
    return -61;
  *(_DWORD *)(dword_1002307C + 4) = sub_10006ED0(2);
  *(_DWORD *)(dword_1002307C + 8) = sub_10006ED0(4);
  *(_DWORD *)(dword_1002307C + 12) = sub_10006ED0(1);
  *(_DWORD *)(dword_1002307C + 16) = sub_10006ED0(3);
  *(_DWORD *)(dword_1002307C + 20) = sub_10006ED0(5);
  *(_DWORD *)(dword_1002307C + 24) = sub_10006ED0(6);
  *(_DWORD *)(dword_1002307C + 28) = sub_10006ED0(7);
  v3 = sub_10006C80();
  if ( v3 == 0 )
  {
    v4 = (char)sub_10006CA0() - 1;
    if ( v4 != 0 )
    {
      v6 = v4 - 2;
      if ( v6 != 0 )
      {
        if ( v6 != 2 )
          goto LABEL_13;
        v7 = sub_10006CE0(v5);
        v8 = sub_10012EB0(v7);
        v9 = sub_10006C90();
      }
      else
      {
        v10 = sub_10006CE0(v5);
        v8 = sub_1000E350(v10);
        v9 = sub_10006C90();
      }
    }
    else
    {
      v8 = sub_10006C90();
      v9 = sub_10006CE0(v11);
    }
    v3 = v9 * v8;
  }
LABEL_13:
  *(_DWORD *)(dword_1002307C + 36) = 2 * v3;
  v12 = sub_10006ED0(8);
  if ( dword_10023080 != 1 )
  {
    if ( dword_10023080 != 2 )
      return -6;
    v13 = 16 * sub_10006C90();
    if ( ((v13 - 1) & v12) != 0 )
      v12 = v13 * (v12 / v13 + 1);
    v12 += 8;
  }
  *(_DWORD *)(dword_1002307C + 32) = v12;
  for ( i = 0; i < 4; ++i )
  {
    *(_BYTE *)(dword_1002307C + i) = (&byte_10020054)[i];
    *(_BYTE *)(dword_1002307C + i + 40) = (&byte_1001D270)[4 * dword_10023080 + i];
  }
  sub_10006F40(0, dword_1002307C, 44);
  return 0;
}

// ---- 100059c0 ENCSetMemAllocator
int __cdecl ENCSetMemAllocator(int a1, int a2, int a3)
{
  dword_100230A4 = a1;
  dword_100230A8 = a2;
  dword_100230AC = a3;
  return a1;
}

// ---- 100059e0 sub_100059E0
int __cdecl sub_100059E0(int a1)
{
  if ( dword_100230A4 != nullptr )
    return ((int (*)())(uintptr_t)(unsigned)dword_100230A4)(a1);
  else
    return 0;
}

// ---- 10005a00 sub_10005A00
int __cdecl sub_10005A00(int a1, int a2)
{
  if ( dword_100230A8 != nullptr )
    return ((int (*)())(uintptr_t)(unsigned)dword_100230A8)(a1, a2);
  else
    return 0;
}

// ---- 10005a20 sub_10005A20
int (__cdecl *__cdecl sub_10005A20(int a1))(int)
{
  int (__cdecl *result)(int); // eax

  result = dword_100230AC;
  if ( dword_100230AC != nullptr )
    return (int (__cdecl *)(int))((int (*)())(uintptr_t)(unsigned)dword_100230AC)(a1);
  return result;
}

// ---- 10005a80 ENCCreateCpu1Chunk
int ENCCreateCpu1Chunk()
{
  int v0; // eax

  v0 = sub_10002310();
  dword_100230FC = v0;
  if ( v0 == 0 )
    return 1;
  LOWORD(v0) = dword_1002008C;
  sub_100022D0(2, v0);
  return 0;
}

// ---- 10005ab0 ENCCreateCpu3Chunk
int ENCCreateCpu3Chunk()
{
  int v0; // eax

  v0 = sub_100027C0();
  dword_100230FC = v0;
  if ( v0 == 0 )
    return 1;
  LOWORD(v0) = dword_1002008C;
  sub_100022D0(4, v0);
  return 0;
}

// ---- 10005b00 ENCCreateHeaderChunk
int ENCCreateHeaderChunk()
{
  int v0; // eax

  v0 = sub_10005140();
  dword_100230FC = v0;
  if ( v0 == 0 )
    return 1;
  LOWORD(v0) = dword_1002008C;
  sub_100022D0(0, v0);
  return 0;
}

// ---- 10005b60 sub_10005B60
int sub_10005B60()
{
  byte_10020081 = (&byte_1001D27C)[byte_10020080];
  dword_100230FC = sub_10007030(&byte_10020080);
  if ( dword_100230FC != 0 || (dword_100230FC = sub_100071F0(), dword_100230FC != 0) )
  {
    sub_100071B0();
    return 0;
  }
  else
  {
    sub_100071E0();
    return 1;
  }
}

// ---- 10005be0 sub_10005BE0
int sub_10005BE0()
{
  int *v0; // esi
  int *v1; // edi
  int v2; // eax
  int v3; // eax
  int v5; // [esp-8h] [ebp-10h]

  v0 = sub_10002790();
  sub_10005DB0(0);
  sub_10005DD0();
  v1 = (int *)sub_10003250();
  v5 = *v1;
  v2 = sub_10006E60(8);
  sub_10008C70(dword_10020088, v2, v5, v1 + 1);
  if ( v0 != nullptr && *((_BYTE *)v0 + 26) == 0 )
    sub_10008C30(v0[1], v0[2]);
  if ( dword_100200B8 != 0 )
  {
    sub_10008BB0(
      *(char *)(dword_100200B8 + 20),
      *(int *)dword_100200B8,
      *(int *)(dword_100200B8 + 4),
      *(char *)(dword_100200B8 + 9),
      *(char *)(dword_100200B8 + 8),
      *(__int16 *)(dword_100200B8 + 10),
      *(int *)(dword_100200B8 + 12),
      *(int *)(dword_100200B8 + 16));
    sub_10008C60(*(_BYTE *)(dword_100200B8 + 21) != 0);
    sub_1000D500(*(int *)(dword_100200B8 + 24));
    sub_1000D510(*(int *)(dword_100200B8 + 28));
  }
  sub_10005DB0(5);
  if ( sub_10006D00() != 0 )
    v3 = sub_10008D80(3);
  else
    v3 = sub_10008D80(2);
  if ( v3 > 0 )
  {
    sub_10005DB0(90);
    sub_10005E10();
    if ( sub_100037B0(v1) == 0 )
    {
      sub_100062B0(-40);
      return 0;
    }
    sub_10005EB0();
    sub_100062B0(dword_100230FC);
    if ( dword_100230FC != 0 )
      goto LABEL_22;
    sub_10005DB0(94);
    if ( sub_10005F60() == 0 )
      goto LABEL_22;
    if ( sub_10005DF0() != 0 )
      return 0;
    sub_10005DB0(95);
    if ( sub_10005B60() != 0 )
    {
      dword_100230FC = 1;
      sub_10005DB0(100);
      return 1;
    }
    else
    {
LABEL_22:
      sub_10006340();
      return 0;
    }
  }
  else
  {
    if ( v3 != 0 )
    {
      sub_100062B0(v3 - 40);
    }
    else
    {
      sub_100062B0(0);
      sub_10006790();
    }
    return 0;
  }
}

// ---- 10005db0 sub_10005DB0
int (__cdecl *__cdecl sub_10005DB0(int a1))(int)
{
  byte_100230F9 = a1;
  return sub_10002230(a1);
}

// ---- 10005dd0 sub_10005DD0
int (__cdecl *sub_10005DD0())(int)
{
  int (__cdecl *result)(int); // eax

  result = (int (__cdecl *)(int))dword_10065CB8;
  if ( dword_10065CB8 != 0 )
  {
    result = sub_10005A20(dword_10065CB8);
    dword_10065CB8 = 0;
  }
  return result;
}

// ---- 10005df0 sub_10005DF0
int sub_10005DF0()
{
  if ( byte_100230F8 == 0 )
    return 0;
  sub_100029E0();
  sub_10006790();
  return 1;
}

// ---- 10005e10 sub_10005E10
char sub_10005E10()
{
  int v0; // eax
  int v1; // esi
  int v2; // esi
  int v3; // ecx
  int TotalSamples; // eax
  int *v5; // edi
  int *v6; // edi

  v0 = sub_10006C50();
  v1 = v0 - 1;
  if ( v0 == 1 )
  {
    (&dword_100230DC)[0] = sub_10006E60(8);
    v2 = sub_10006C90();
    TotalSamples = sub_10006CE0(v3);
    dword_100230B4 = TotalSamples * v2;
  }
  else
  {
    LOBYTE(TotalSamples) = byte_10020080;
    if ( byte_10020080 == 3 )
    {
      TotalSamples = OctGetTotalSamples();
      dword_100230B4 = TotalSamples;
      if ( v1 >= 0 )
      {
        v5 = &(&dword_100230DC)[v1];
        do
        {
          TotalSamples = OctGetBandAdrs(v1, 0);
          *v5 = TotalSamples;
          --v1;
          --v5;
        }
        while ( v1 >= 0 );
      }
    }
    else if ( byte_10020080 == 5 )
    {
      TotalSamples = PolGetTotalSamples();
      dword_100230B4 = TotalSamples;
      if ( v1 >= 0 )
      {
        v6 = &(&dword_100230DC)[v1];
        do
        {
          TotalSamples = PolGetBandAdrs(v1);
          *v6 = TotalSamples;
          --v1;
          --v6;
        }
        while ( v1 >= 0 );
      }
    }
  }
  return TotalSamples;
}

// ---- 10005eb0 sub_10005EB0
int sub_10005EB0()
{
  int v0; // esi
  int result; // eax

  v0 = dword_1002008C;
  if ( sub_10006E60(5) != 0 )
    sub_100022D0(5, v0);
  result = sub_100028C0(v0);
  dword_100230FC = result;
  if ( result == 0 )
  {
    sub_10005DB0(91);
    dword_100230FC = sub_10002C30();
    if ( dword_100230FC != 0 )
      return sub_100029E0();
    result = sub_10005DF0();
    if ( result == 0 )
    {
      sub_10005DB0(92);
      dword_100230FC = sub_10002C90();
      if ( dword_100230FC != 0 )
        return sub_100029E0();
      result = sub_10005DF0();
      if ( result == 0 )
      {
        sub_10005DB0(93);
        dword_100230FC = sub_10002A90();
        if ( dword_100230FC != 0 )
          return sub_100029E0();
        result = sub_10005DF0();
        if ( result == 0 )
          return sub_10002D10();
      }
    }
  }
  return result;
}

// ---- 10005f60 sub_10005F60
int sub_10005F60()
{
  dword_100230FC = sub_100025C0((_WORD)dword_1002008C);
  if ( dword_100230FC == 0 )
  {
    dword_100230FC = sub_10002690();
    if ( dword_100230FC == 0 )
      return 1;
  }
  sub_10002660();
  return 0;
}

// ---- 10005fa0 sub_10005FA0
int sub_10005FA0()
{
  if ( sub_10005FD0() == 0 )
    return 0;
  dword_100230FC = 1;
  sub_10005DB0(100);
  return 1;
}

// ---- 10005fd0 sub_10005FD0
int sub_10005FD0()
{
  char frame_[40] __attribute__((aligned(8)));
#define v12 (*(int *)(frame_ + 0))
#define v13 (*(int *)(frame_ + 4))
#define v14 (*(int *)(frame_ + 24))
#define v15 (*(double *)(frame_ + 24))
#define v16 (*(double *)(frame_ + 32))
  char v0; // bl
  int v1; // ebp
  int v2; // esi
  int v3; // eax
  int v4; // eax
  int v5; // eax
  int v6; // edi
  int v7; // esi
  int v8; // eax
  int v9; // eax
  int v10; // eax
  int result; // eax






  v0 = byte_10020080;
  v16 = 0.0;
  byte_10020080 = 3;
  sub_10005DB0(0);
  v1 = dword_10020088;
  v14 = dword_10020088;
  v2 = sub_10003110(byte_10023100);
  v13 = sub_10006C90();
  v3 = sub_10006E60(8);
  OctConstruct(v3, v1, v13);
  v12 = sub_10006C90();
  v4 = sub_10006CF0();
  sub_10010380(v4, v1, v12, v2);
  v5 = sub_10006C90();
  sub_1000D9C0(dword_10020084, v1, v5, 0);
  sub_10005DB0(5);
  v6 = 0;
  v15 = 348160.0 / (double)v14;
  if ( v1 <= 0 )
  {
LABEL_10:
    sub_1000E290();
    sub_10005DB0(90);
    sub_10005E10();
    byte_10020080 = v0;
    result = sub_100037B0(nullptr);
    if ( result == 0 )
    {
      dword_100230FC = -10;
      return result;
    }
    sub_10005EB0();
    sub_100062B0(dword_100230FC);
    if ( dword_100230FC != 0 )
      goto LABEL_22;
    sub_10005DB0(94);
    if ( sub_10005F60() == 0 )
      goto LABEL_22;
    if ( sub_10005DF0() != 0 )
      return 0;
    sub_10005DB0(95);
    if ( sub_10005B60() != 0 )
    {
      return 1;
    }
    else
    {
LABEL_22:
      sub_10006340();
      return 0;
    }
  }
  else
  {
    while ( 1 )
    {
      if ( v6 + 4096 >= v1 )
        v7 = v1 - v6;
      else
        v7 = 4096;
      sub_10005DB0((__int64)v16);
      v8 = OctDivide(v7);
      if ( v8 <= 0 )
      {
        sub_100062B0(v8 - 20);
        return 0;
      }
      v9 = sub_10010490(v7);
      if ( v9 <= 0 )
      {
        sub_100062B0(v9 - 30);
        return 0;
      }
      v6 += v7;
      v10 = sub_1000DAF0(v6);
      if ( v10 < 0 )
      {
        sub_100062B0(v10 - 50);
        return 0;
      }
      if ( byte_100230F8 != 0 )
        break;
      v16 = v15 + v16;
      if ( v6 >= v1 )
        goto LABEL_10;
    }
    sub_100062B0(0);
    sub_10006790();
    return 0;
  }
}
#undef v12
#undef v13
#undef v14
#undef v15
#undef v16


// ---- 10006210 sub_10006210
int sub_10006210()
{
  int result; // eax
  int v1; // esi
  int v2; // eax
  int v3; // eax
  int v4; // eax

  result = sub_10005FD0();
  if ( result != 0 )
  {
    v1 = dword_10020088;
    byte_100230D8 = 1;
    v2 = sub_10006C90();
    if ( (int)OctReSynth(&dword_100230DC, v1, v2) > 0 )
    {
      sub_10005DB0(98);
      v3 = sub_10006C90();
      PolConstruct((&dword_100230DC)[0], v1, v3);
      v4 = PolDivide(v1);
      if ( v4 > 0 )
      {
        PolPadZero();
        sub_10005E10();
        PolDestruct();
        dword_100230FC = 1;
        sub_10005DB0(100);
        return 1;
      }
      else
      {
        sub_100062B0(v4 - 20);
        return 0;
      }
    }
    else
    {
      return 0;
    }
  }
  else
  {
    byte_10020080 = 5;
  }
  return result;
}

// ---- 100062b0 sub_100062B0
int (__cdecl *__cdecl sub_100062B0(int a1))(int)
{
  int (__cdecl *result)(int); // eax

  if ( byte_10020080 == 1 )
  {
    sub_10008D40();
    goto LABEL_11;
  }
  if ( byte_10020080 != 3 )
  {
    if ( byte_10020080 == 5 )
    {
      sub_100103E0();
      sub_1000DA90();
      if ( a1 < 0 )
        sub_10015450();
      OctDestruct();
      PolDestruct();
      sub_10002D10();
      result = sub_10005DD0();
      dword_100230FC = a1;
      return result;
    }
LABEL_11:
    sub_10002D10();
    result = sub_10005DD0();
    dword_100230FC = a1;
    return result;
  }
  sub_100103E0();
  sub_1000DA90();
  if ( a1 < 0 )
    sub_1000FB30();
  OctDestruct();
  sub_10002D10();
  result = sub_10005DD0();
  dword_100230FC = a1;
  return result;
}

// ---- 100063a0 ENCInitEncode
int ENCInitEncode()
{
  int *v0; // eax

  byte_100230B0 = 0;
  byte_100230F8 = 0;
  byte_100230D8 = 0;
  byte_100230F9 = 0;
  dword_10023104 = 0;
  dword_100230FC = 0;
  byte_10023100 = 0;
  dword_100230B4 = 0;
  byte_10020080 = 0;
  byte_1002009B = 1;
  dword_100200B8 = 0;
  byte_1002009A = 0;
  byte_1002009C = 1;
  byte_1002009D = 1;
  sub_10001C80((int)&byte_10020080);
  v0 = (int *)&unk_100230F4;
  do
    *v0-- = 0;
  while ( (int)v0 >= (int)&dword_100230DC );
  sub_10005DD0();
  sub_10002CE0();
  sub_10005120();
  sub_10002300();
  sub_100027A0();
  return sub_10008AE0(1);
}

// ---- 10006440 ENCCanEncode
BOOL __cdecl ENCCanEncode(int a1)
{
  BOOL result; // eax

  result = a1 >= 2205;
  if ( (unsigned int)a1 > 0x8000000 )
    return false;
  return result;
}

// ---- 10006460 ENCGetEvent
int __cdecl ENCGetEvent(int a1)
{
  int result; // eax
  __int16 v2; // ax

  if ( byte_10020080 != 0 )
  {
    if ( dword_10065CB8 == 0 )
    {
      if ( a1 == byte_10020083 )
      {
        dword_100230FC = sub_10003390(byte_10020080);
        if ( dword_100230FC != 0 )
          return 0;
        byte_10023100 = 1;
        goto LABEL_21;
      }
      result = sub_100059E0(16128);
      dword_10065CB8 = result;
      if ( result == 0 )
        return result;
      sub_10002D10();
      dword_100230FC = sub_10002DF0();
      if ( dword_100230FC != 0 )
        return 0;
      dword_100230FC = sub_10002E50();
      if ( dword_100230FC != 0 )
        return 0;
      goto LABEL_20;
    }
  }
  else if ( dword_10065CB8 == 0 )
  {
    result = sub_100059E0(16128);
    dword_10065CB8 = result;
    if ( result == 0 )
      return result;
    sub_10002D10();
    dword_100230FC = sub_10002DF0();
    if ( dword_100230FC != 0 )
      return 0;
    sub_10006D70(0);
    v2 = sub_1000D790();
    sub_10006D80(v2);
    if ( dword_100200A4 > dword_10020088 )
      dword_100200A4 = dword_10020088;
    dword_100230FC = sub_10002E50();
    if ( dword_100230FC != 0 )
      return 0;
LABEL_20:
    byte_10023100 = 0;
  }
LABEL_21:
  byte_10020083 = a1;
  result = sub_10002ED0(0, dword_10020088);
  dword_10023104 = result;
  if ( result == 0 )
    dword_100230FC = -10;
  if ( dword_100200A0 == dword_100200A4 )
  {
    dword_100200A0 = 0;
    dword_100200A4 = dword_10020088;
  }
  return result;
}

// ---- 10006650 ENCStartEncode
int __cdecl ENCStartEncode(int a1)
{
  char v1; // al
  int result; // eax
  bool v3; // cc

  byte_100230B0 = 1;
  byte_100230D8 = 0;
  v1 = (&byte_1001D27C)[a1];
  dword_100230FC = 0;
  byte_10020081 = v1;
  result = a1 - 1;
  byte_10020080 = a1;
  if ( a1 == 1 )
  {
    v3 = dword_10020088 < 220;
  }
  else
  {
    result = a1 - 3;
    if ( a1 != 3 )
    {
      result = a1 - 5;
      if ( a1 != 5 )
      {
        dword_100230FC = -3;
        return result;
      }
    }
    v3 = dword_10020088 < 2205;
  }
  if ( v3 )
  {
    dword_100230FC = -4;
  }
  else
  {
    result = sub_10003630();
    dword_100200B0 = result;
    if ( result >= 0 )
    {
      if ( dword_10065CB8 != 0 )
        return ((int (*)())(uintptr_t)(unsigned)funcs_10006702[a1])();
      result = sub_100059E0(16128);
      dword_10065CB8 = result;
      if ( result != 0 )
        return ((int (*)())(uintptr_t)(unsigned)funcs_10006702[a1])();
      else
        dword_100230FC = -7;
    }
    else
    {
      dword_100230FC = -18;
    }
  }
  return result;
}

// ---- 10006710 ENCEndEncode
char ENCEndEncode()
{
  char result; // al

  byte_100230D8 = 0;
  sub_10002D10();
  dword_10023104 = 0;
  sub_10005DD0();
  result = byte_100230B0;
  if ( byte_100230B0 != 0 )
    byte_100230B0 = 0;
  return result;
}

// ---- 10006810 ENCGetStatus
int ENCGetStatus()
{
  return dword_100230FC;
}

// ---- 10006a90 ENCModifyPhraseLoop
int __cdecl ENCModifyPhraseLoop(int a1, int a2, int a3)
{
  int v3; // ecx
  int v4; // esi
  int v5; // ecx
  int v6; // edi
  int *v8; // eax

  v4 = a1;
  if ( a1 < 0 )
    v4 = 0;
  v6 = a2;
  if ( a2 > sub_10006CE0(v3) )
    v6 = sub_10006CE0(v5);
  if ( v4 >= v6 )
    return -16;
  if ( a3 <= 0 || a3 >= 3 )
    return -19;
  sub_10006D30(v4);
  sub_10006D50(v6);
  sub_10006D10(a3);
  v8 = sub_10002790();
  v8[2] = v6;
  v8[1] = v4;
  *((_BYTE *)v8 + 24) = a3;
  return 0;
}

// ---- 10006be0 ENCGetMaxSize
int __cdecl ENCGetMaxSize(int a1, int a2)
{
  unsigned int v2; // esi
  unsigned int v3; // eax

  v2 = a2 * sub_1000E350(a1);
  v3 = a2 * sub_10012EB0(a1);
  if ( v2 <= v3 )
    return 2 * v3;
  else
    return 2 * v2;
}

// ---- 10006c50 sub_10006C50
int sub_10006C50()
{
  if ( byte_10020080 == 1 )
    return 1;
  if ( byte_10020080 == 3 || byte_10020080 == 5 )
    return 7;
  return 0;
}

// ---- 10006c80 sub_10006C80
int sub_10006C80()
{
  return dword_100230B4;
}

// ---- 10006c90 sub_10006C90
int sub_10006C90()
{
  return byte_10020082;
}

// ---- 10006ca0 sub_10006CA0
char sub_10006CA0()
{
  return byte_10020080;
}

// ---- 10006cb0 sub_10006CB0
char sub_10006CB0()
{
  return byte_10020081;
}

// ---- 10006cc0 sub_10006CC0
char sub_10006CC0()
{
  return byte_10020083;
}

// ---- 10006cd0 sub_10006CD0
__int16 sub_10006CD0()
{
  return dword_1002008C;
}

// ---- 10006ce0 sub_10006CE0
int sub_10006CE0()
{
  return dword_10020088;
}

// ---- 10006cf0 sub_10006CF0
int sub_10006CF0()
{
  return 44100;
}

// ---- 10006d00 sub_10006D00
BOOL sub_10006D00()
{
  return byte_10020082 == 2;
}

// ---- 10006d10 sub_10006D10
char __cdecl sub_10006D10(char a1)
{
  byte_1002009B = a1;
  return a1;
}

// ---- 10006d20 sub_10006D20
int sub_10006D20()
{
  return byte_1002009B;
}

// ---- 10006d30 sub_10006D30
int __cdecl sub_10006D30(int a1)
{
  dword_100200A0 = a1;
  return a1;
}

// ---- 10006d40 sub_10006D40
int sub_10006D40()
{
  return dword_100200A0;
}

// ---- 10006d50 sub_10006D50
int __cdecl sub_10006D50(int a1)
{
  dword_100200A4 = a1;
  return a1;
}

// ---- 10006d60 sub_10006D60
int sub_10006D60()
{
  return dword_100200A4;
}

// ---- 10006d70 sub_10006D70
__int16 __cdecl sub_10006D70(__int16 a1)
{
  word_100200B4 = a1;
  return a1;
}

// ---- 10006d80 sub_10006D80
__int16 __cdecl sub_10006D80(__int16 a1)
{
  word_100200B6 = a1;
  return a1;
}

// ---- 10006d90 sub_10006D90
int sub_10006D90()
{
  return dword_100200B0;
}

// ---- 10006da0 sub_10006DA0
int __cdecl sub_10006DA0(int a1)
{
  dword_100200AC = a1;
  return a1;
}

// ---- 10006dc0 sub_10006DC0
int sub_10006DC0()
{
  return byte_1002009C;
}

// ---- 10006de0 sub_10006DE0
int sub_10006DE0()
{
  return byte_1002009D;
}

// ---- 10006df0 sub_10006DF0
__int16 sub_10006DF0()
{
  return HIWORD(dword_1002008C);
}

// ---- 10006e00 sub_10006E00
int sub_10006E00()
{
  return dword_10020094;
}

// ---- 10006e10 sub_10006E10
char sub_10006E10()
{
  return byte_10020090;
}

// ---- 10006e20 sub_10006E20
char sub_10006E20()
{
  return byte_10020091;
}

// ---- 10006e30 sub_10006E30
char sub_10006E30()
{
  return byte_10020092;
}

// ---- 10006e40 sub_10006E40
char sub_10006E40()
{
  return byte_10020093;
}

// ---- 10006e50 sub_10006E50
int sub_10006E50()
{
  return dword_100200A8;
}

// ---- 10006e60 sub_10006E60
int __cdecl sub_10006E60(int a1)
{
  int result; // eax

  switch ( a1 )
  {
    case 0:
      result = dword_100200BC;
      break;
    case 1:
      result = dword_100200C4;
      break;
    case 2:
      result = dword_100200CC;
      break;
    case 3:
      result = dword_100200D4;
      break;
    case 4:
      result = dword_100200DC;
      break;
    case 5:
      result = dword_100200E4;
      break;
    case 6:
      result = dword_100200EC;
      break;
    case 7:
      result = dword_100200F4;
      break;
    case 8:
      result = dword_100200FC;
      break;
    default:
      result = 0;
      break;
  }
  return result;
}

// ---- 10006ed0 sub_10006ED0
int __cdecl sub_10006ED0(int a1)
{
  int result; // eax

  switch ( a1 )
  {
    case 0:
      result = dword_100200C0;
      break;
    case 1:
      result = dword_100200C8;
      break;
    case 2:
      result = dword_100200D0;
      break;
    case 3:
      result = dword_100200D8;
      break;
    case 4:
      result = dword_100200E0;
      break;
    case 5:
      result = dword_100200E8;
      break;
    case 6:
      result = dword_100200F0;
      break;
    case 7:
      result = dword_100200F8;
      break;
    case 8:
      result = dword_10020100;
      break;
    default:
      result = 0;
      break;
  }
  return result;
}

// ---- 10006f40 sub_10006F40
int __cdecl sub_10006F40(int a1, int a2, int a3)
{
  int result; // eax

  result = a1;
  switch ( a1 )
  {
    case 0:
      dword_100200BC = a2;
      dword_100200C0 = a3;
      result = a2;
      break;
    case 1:
      dword_100200C4 = a2;
      dword_100200C8 = a3;
      result = a3;
      break;
    case 2:
      dword_100200CC = a2;
      dword_100200D0 = a3;
      break;
    case 3:
      dword_100200D4 = a2;
      dword_100200D8 = a3;
      result = a2;
      break;
    case 4:
      dword_100200DC = a2;
      dword_100200E0 = a3;
      result = a3;
      break;
    case 5:
      dword_100200E4 = a2;
      dword_100200E8 = a3;
      break;
    case 6:
      dword_100200EC = a2;
      dword_100200F0 = a3;
      result = a2;
      break;
    case 7:
      dword_100200F4 = a2;
      dword_100200F8 = a3;
      result = a3;
      break;
    case 8:
      dword_100200FC = a2;
      dword_10020100 = a3;
      break;
    default:
      return result;
  }
  return result;
}

// ---- 10007030 sub_10007030
int __cdecl sub_10007030(int a1)
{
  int v1; // edi
  int v3; // eax
  int v4; // edx
  int v5; // eax

  v1 = 0;
  if ( a1 == 0 )
    return -95;
  dword_10023138 = a1;
  dword_10023120 = *(_DWORD *)(a1 + 4);
  dword_10023110 = 24 * *(_DWORD *)(a1 + 48) + 91;
  if ( *(_BYTE *)(a1 + 26) != 0 )
  {
    v1 = 14 * (__int64)((double)*(int *)(a1 + 8) / ((double)dword_10023120 * 0.02) + 1.0);
    dword_10023110 += v1;
  }
  v3 = sub_10006ED0(7);
  if ( v3 != 0 )
  {
    LOWORD(v3) = *(_WORD *)(a1 + 12);
    sub_100022D0(7, v3);
  }
  LOWORD(v4) = *(_WORD *)(a1 + 12);
  v5 = sub_10002270(7, v4, dword_10023110);
  dword_10023128 = v5;
  if ( v5 == 0 )
    return -96;
  sub_10006F40(7, v5, dword_10023110);
  dword_10023124 = 0;
  dword_10023118 = 0;
  dword_1002312C = 0;
  sub_10007E00(0);
  dbl_10023130 = (double)*(int *)(a1 + 20) * 0.0001;
  dbl_10023108 = (double)*(__int16 *)(a1 + 24) * dbl_10023130 * 0x1.1111111111111p-6;
  dword_10023114 = *(_BYTE *)a1 != 1 ? 2 : 0;
  dword_1002311C = sub_10005A00(*(_DWORD *)(a1 + 48), 12);
  if ( dword_1002311C == 0 )
    return -96;
  if ( sub_10007D80(a1) == 0 )
    return -96;
  if ( sub_100088D0(a1, v1) == 0 )
    return -96;
  sub_10008430();
  return 0;
}

// ---- 100071e0 sub_100071E0
int (__cdecl *sub_100071E0())(int)
{
  int (__cdecl *result)(int); // eax

  sub_10008920();
  sub_10007DE0();
  result = (int (__cdecl *)(int))dword_1002311C;
  if ( dword_1002311C != 0 )
  {
    result = sub_10005A20(dword_1002311C);
    dword_1002311C = 0;
  }
  return result;
}

// ---- 100071f0 sub_100071F0
int sub_100071F0()
{
  unsigned int v1; // eax
  int v2; // ecx
  int v3; // eax

  if ( sub_10007B50() == 0 )
    return -95;
  if ( sub_100072E0() == 0 )
    return -95;
  v1 = sub_100084C0();
  v2 = dword_10023110;
  if ( dword_10023110 == v1 )
  {
    v3 = dword_10023128;
  }
  else
  {
    if ( dword_10023110 < v1 )
      return -95;
    dword_10023110 = v1;
    LOWORD(v2) = *(_WORD *)(dword_10023138 + 12);
    v3 = sub_100022A0(7, v2, v1);
    dword_10023128 = v3;
    if ( v3 == 0 )
      return -96;
    v2 = dword_10023110;
  }
  sub_10006F40(7, v3, v2);
  if ( sub_10008960(dword_10023128, dword_10023110) == 0 )
    return -95;
  if ( sub_10006CA0() != 1 || sub_10008360() != 0 )
    return 0;
  return -95;
}

// ---- 100072a0 sub_100072A0
char __cdecl sub_100072A0(char a1)
{
  byte_1002313C = a1;
  return a1;
}

// ---- 100072b0 sub_100072B0
int sub_100072B0()
{
  return dword_10023120;
}

// ---- 100072e0 sub_100072E0
int sub_100072E0()
{
  char frame_[128] __attribute__((aligned(8)));
#define v29 (*(int *)(frame_ + 4))
#define v30 (*(int *)(frame_ + 8))
#define v31 (*(int *)(frame_ + 12))
#define v32 (*(int *)(frame_ + 16))
#define v33 (*(int *)(frame_ + 20))
#define v34 (*(double *)(frame_ + 24))
#define v35 (*(int *)(frame_ + 36))
#define v36 (*(int *)(frame_ + 40))
#define v37 (*(int *)(frame_ + 44))
#define v38 (*(int *)(frame_ + 48))
#define v39 (*(int *)(frame_ + 52))
#define v40 (*(int *)(frame_ + 56))
#define v41 (*(int *)(frame_ + 60))
#define v42 (*(int *)(frame_ + 64))
#define v43 (*(int *)(frame_ + 68))
#define v44 (*(int *)(frame_ + 72))
#define v45 (*(int *)(frame_ + 76))
#define v46 (*(int *)(frame_ + 80))
#define v47 (*(int *)(frame_ + 84))
#define v48 (*(double *)(frame_ + 88))
#define v49 (*(int *)(frame_ + 100))
#define v50 (*(int *)(frame_ + 104))
#define v51 (*(int *)(frame_ + 108))
#define v52 ((_BYTE *)(frame_ + 112))
#define v53 (*(double *)(frame_ + 120))
  int v0; // ebx
  int v1; // edx
  int v2; // ebp
  int v3; // esi
  char v4; // al
  int v5; // eax
  int v6; // edx
  char v7; // cl
  int v8; // edi
  int v9; // ecx
  char v10; // dl
  _BYTE v11; // al
  int v12; // ebp
  int v13; // edi
  int v14; // ebx
  int v15; // esi
  BOOL v16; // eax
  int v17; // edx
  int v18; // ebx
  int v19; // eax
  __int16 *v20; // edx
  int v21; // esi
  int v22; // eax
  double v23; // st7
  int v24; // eax
  double v25; // st7
  __int64 v26; // rax
  int v27; // esi


























  v0 = 0;
  v48 = -1.0;
  v36 = 0;
  v45 = (__int64)((double)dword_10023120 * 0.02);
  dword_10023124 = 0;
  v39 = 0;
  v1 = (_QWORD)(1374389535LL * *(int *)(dword_10023138 + 8)) >> 32;
  v38 = 0;
  v41 = 0;
  v2 = ((unsigned int)v1 >> 31) + (v1 >> 5);
  v42 = 0;
  v44 = v2;
  v37 = v2;
  if ( dword_10023118 == 0 )
    return 1;
  dword_1002312C = 0;
  sub_10008640();
  sub_100084D0(77);
  sub_100084D0(84);
  sub_100084D0(114);
  sub_100084D0(107);
  v3 = sub_100084C0();
  v47 = v3;
  sub_10008560(0);
  sub_100084D0(0);
  sub_100084D0(255);
  sub_100084D0(88);
  sub_100084D0(4);
  sub_100084D0(*(_BYTE *)(dword_10023138 + 18));
  v4 = sub_100079F0(*(char *)(dword_10023138 + 19));
  sub_100084D0(v4);
  sub_100084D0(24);
  sub_100084D0(8);
  sub_100084D0(0);
  sub_100084D0(255);
  sub_100084D0(81);
  sub_100084D0(3);
  sub_10008530((__int64)(60000000.0 / dbl_10023130));
  sub_10007BF0(12, 0);
  sub_10008690();
  v35 = 0;
  sub_10007AB0(&v49);
  v5 = dword_10023138;
  v6 = *(_DWORD *)(dword_10023138 + 32);
  v43 = *(_DWORD *)(dword_10023138 + 36);
  v7 = *(_BYTE *)(dword_10023138 + 16);
  v30 = 0;
  v8 = *(_DWORD *)(dword_10023138 + 8);
  LOBYTE(v31) = v7;
  v9 = 0;
  v40 = v6;
  v46 = v8;
  v29 = 0;
  if ( v8 < 0 )
  {
LABEL_79:
    v32 = sub_10007A90(v8);
    sub_100085F0(v32 - v30);
    sub_100084D0(255);
    sub_100084D0(47);
    sub_100084D0(0);
    v29 = sub_100084C0();
    sub_100085A0(v3, v29 - v3 - 4);
    if ( (v29 & 1) != 0 )
      sub_100084D0(0);
    return 1;
  }
  while ( 1 )
  {
    if ( v9 >= v6 && v6 != -1 )
    {
      sub_10007A50(&v32, &v29, &v30);
      sub_10008870();
      v9 = v29;
      v5 = dword_10023138;
      v40 = -1;
    }
    if ( v35 == 0 && v9 != v8 && v9 >= v49 )
    {
      v10 = dword_1002312C;
      if ( dword_10023118 > (unsigned int)dword_1002312C )
      {
        v35 = 1;
        if ( dword_10023114 != 0 )
        {
          if ( dword_10023114 == 1 )
          {
LABEL_16:
            LOBYTE(v31) = v10;
LABEL_20:
            sub_10007A50(&v32, &v29, &v30);
            sub_10008810(dword_1002312C + 1);
            sub_10007A50(&v32, &v29, &v30);
            sub_100084D0(byte_1002313C - 112);
            sub_100084D0(v31);
            sub_100084D0(127);
            v9 = v29;
            ++dword_1002312C;
            v5 = dword_10023138;
            v49 = -1;
            goto LABEL_21;
          }
          if ( dword_10023114 != 2 )
          {
            v10 = *(_BYTE *)(v5 + 16);
            goto LABEL_16;
          }
          v11 = *(_BYTE *)(v5 + 16);
        }
        else
        {
          sub_10007E30(v51, v52);
          v11 = v52[0];
        }
        LOBYTE(v31) = v11;
        goto LABEL_20;
      }
    }
LABEL_21:
    if ( v9 >= v37 )
    {
      v37 += v2;
      ++dword_10023124;
    }
    if ( *(_BYTE *)(v5 + 26) == 0 || v9 < v0 )
      goto LABEL_68;
    v12 = 0x7FFF;
    v13 = -32768;
    v14 = v45 + v0;
    v33 = 0x7FFF;
    LODWORD(v34) = -32768;
    v36 = v14;
    v15 = sub_10006E60(8);
    v16 = sub_10006D00();
    v9 = v29;
    if ( v16 )
    {
      if ( v29 >= v14 )
        goto LABEL_44;
      v17 = v29;
      LODWORD(v34) = *(_DWORD *)(dword_10023138 + 8);
      do
      {
        if ( v17 >= SLODWORD(v34) )
          break;
        v18 = *(__int16 *)(v15 + 4 * v29);
        v19 = (v18 + *(__int16 *)(v15 + 4 * v29 + 2)) >> 1;
        if ( v13 < v19 )
          v13 = (v18 + *(__int16 *)(v15 + 4 * v29 + 2)) >> 1;
        if ( v12 >= v19 )
          v12 = (v18 + *(__int16 *)(v15 + 4 * v29 + 2)) >> 1;
        ++v17;
      }
      while ( v17 < v36 );
    }
    else
    {
      v20 = (__int16 *)(v15 + 2 * v29);
      if ( v29 >= v14 )
        goto LABEL_44;
      v21 = v29;
      do
      {
        if ( v21 >= *(_DWORD *)(dword_10023138 + 8) )
          break;
        v22 = *v20++;
        if ( v13 < v22 )
          v13 = v22;
        if ( v12 >= v22 )
          v12 = v22;
        ++v21;
      }
      while ( v21 < v36 );
    }
    v33 = v12;
    LODWORD(v34) = v13;
LABEL_44:
    if ( (int)abs32(v12) <= (int)abs32(v13) )
      v23 = (double)SLODWORD(v34) * 0.000030517578125;
    else
      v23 = (double)v33 * -0.000030517578125;
    v34 = v23 * 127.0;
    if ( v34 >= 0.0 )
    {
      if ( v34 > 127.0 )
        v34 = 127.0;
    }
    else
    {
      v34 = 0.0;
    }
    if ( v48 != v34 )
    {
      sub_10007A50(&v32, &v29, &v30);
      sub_100084D0(byte_1002313C - 80);
      sub_100084D0(11);
      sub_100084D0((__int64)v34);
      v9 = v29;
      v48 = v34;
    }
    if ( *(_BYTE *)dword_10023138 == 1 )
    {
      if ( v35 != 0 )
      {
        v24 = sub_10008300(v9);
        if ( v24 > 0 )
        {
          sub_10007C80(v24, v52);
          v38 = (_BYTE)v31;
          v25 = ((double)v52[0] - (double)(_BYTE)v31 + v53 * 0.01) * 0.08333333333333333;
          if ( v25 > 1.2 || v25 < -1.2 )
          {
            v38 = v39;
            goto LABEL_67;
          }
          if ( v25 <= 1.0 )
          {
            if ( v25 < -1.0 )
              v25 = -1.0;
          }
          else
          {
            v25 = 1.0;
          }
          v26 = (__int64)(v25 * -8191.0);
          v38 = 0x2000 - v26;
          v41 = -(char)v26 & 0x7F;
          v42 = ((0x2000 - (int)v26) / 128) & 0x7F;
        }
        v9 = v29;
      }
      v27 = v38;
      if ( v39 != v38 && v34 > 0.0 )
      {
        sub_10007A50(&v32, &v29, &v30);
        sub_100084D0(byte_1002313C - 32);
        sub_100084D0(v41);
        sub_100084D0(v42);
        v39 = v27;
LABEL_67:
        v9 = v29;
      }
    }
LABEL_68:
    if ( v9 == v43 )
    {
      sub_10007A50(&v32, &v29, &v30);
      sub_100088A0();
      v9 = v29;
      v43 = -1;
    }
    if ( v35 != 0 && v9 >= v50 )
    {
      v35 = 0;
      sub_10007A50(&v32, &v29, &v30);
      sub_100084D0(byte_1002313C + 0x80);
      sub_100084D0(v31);
      sub_100084D0(127);
      v50 = -1;
    }
    else if ( v50 != -1 )
    {
      goto LABEL_76;
    }
    sub_10007AB0(&v49);
LABEL_76:
    if ( sub_10008940(v9) == 0 )
      return 0;
    v8 = v46;
    v9 = ++v29;
    if ( v29 > v46 )
    {
      v3 = v47;
      goto LABEL_79;
    }
    v5 = dword_10023138;
    v6 = v40;
    v2 = v44;
    v0 = v36;
  }
}
#undef v29
#undef v30
#undef v31
#undef v32
#undef v33
#undef v34
#undef v35
#undef v36
#undef v37
#undef v38
#undef v39
#undef v40
#undef v41
#undef v42
#undef v43
#undef v44
#undef v45
#undef v46
#undef v47
#undef v48
#undef v49
#undef v50
#undef v51
#undef v52
#undef v53


// ---- 100079f0 sub_100079F0
int __cdecl sub_100079F0(int a1)
{
  int result; // eax

  switch ( a1 )
  {
    case 1:
      result = 0;
      break;
    case 2:
      result = 1;
      break;
    case 8:
      result = 3;
      break;
    case 16:
      result = 4;
      break;
    default:
      result = 2;
      break;
  }
  return result;
}

// ---- 10007a50 sub_10007A50
int __cdecl sub_10007A50(int *a1, int *a2, int *a3)
{
  int v3; // eax
  int v4; // eax
  int result; // eax

  v3 = sub_10007A90(*a2);
  *a1 = v3;
  v4 = v3 - *a3;
  if ( v4 < 0 )
    v4 = 0;
  result = sub_100085F0(v4);
  *a3 = *a1;
  return result;
}

// ---- 10007a90 sub_10007A90
__int64 __cdecl sub_10007A90(int a1)
{
  return (__int64)((double)a1 / (double)dword_10023120 * dbl_10023108 + 0.5);
}

// ---- 10007ab0 sub_10007AB0
int __cdecl sub_10007AB0(_DWORD *a1)
{
  if ( a1 == nullptr || dword_1002311C == 0 )
    return 0;
  if ( dword_1002312C < (unsigned int)dword_10023118 )
  {
    *a1 = *(_DWORD *)(dword_1002311C + 12 * dword_1002312C);
    a1[1] = *(_DWORD *)(dword_1002311C + 12 * dword_1002312C + 4);
    a1[2] = *(_DWORD *)(dword_1002311C + 12 * dword_1002312C + 8);
  }
  else
  {
    *a1 = -1;
    a1[1] = -1;
  }
  return 1;
}

// ---- 10007b30 sub_10007B30
int __cdecl sub_10007B30(int a1)
{
  return *(int *)(dword_1002311C + 12 * a1 + 8);
}

// ---- 10007b50 sub_10007B50
BOOL sub_10007B50()
{
  dword_10023118 = 0;
  if ( dword_10023114 != 0 )
    sub_10007F20();
  else
    sub_10007F80();
  return dword_10023118 != 0;
}

// ---- 10007b90 sub_10007B90
int __cdecl sub_10007B90(int a1, int a2, int a3)
{
  int result; // eax

  if ( dword_1002311C != 0 )
  {
    *(int *)(dword_1002311C + 12 * dword_10023118) = a1;
    *(int *)(dword_1002311C + 12 * dword_10023118 + 4) = a2;
    *(int *)(dword_1002311C + 12 * dword_10023118 + 8) = a3;
    return ++dword_10023118;
  }
  return result;
}

// ---- 10007bf0 sub_10007BF0
int __cdecl sub_10007BF0(char a1, char a2)
{
  char frame_[8] __attribute__((aligned(8)));
#define v3 (*(char *)(frame_ + 4))


  v3 = byte_1002313C - 80;
  sub_100084D0(0);
  sub_100084D0(v3);
  sub_100084D0(101);
  sub_100084D0(0);
  sub_100084D0(0);
  sub_100084D0(v3);
  sub_100084D0(100);
  sub_100084D0(0);
  sub_100084D0(0);
  sub_100084D0(v3);
  sub_100084D0(6);
  sub_100084D0(a1);
  sub_100084D0(0);
  sub_100084D0(v3);
  sub_100084D0(38);
  return sub_100084D0(a2);
}
#undef v3


// ---- 10007d80 sub_10007D80
BOOL __cdecl sub_10007D80(int a1)
{
  int v1; // eax

  dword_10023188 = a1;
  v1 = *(int *)(a1 + 48);
  dword_10023178 = 0;
  dword_10023180 = v1;
  dword_10023140 = 0;
  dword_10023184 = 0;
  dword_1002317C = 0;
  dword_10023174 = 0;
  dword_10023190 = sub_100059E0(12 * v1);
  return dword_10023190 != 0;
}

// ---- 10007de0 sub_10007DE0
int (__cdecl *sub_10007DE0())(int)
{
  int (__cdecl *result)(int); // eax

  result = (int (__cdecl *)(int))dword_10023190;
  if ( dword_10023190 != 0 )
  {
    result = sub_10005A20(dword_10023190);
    dword_10023190 = 0;
  }
  return result;
}

// ---- 10007e00 sub_10007E00
char __cdecl sub_10007E00(char a1)
{
  byte_1002318C = a1;
  return a1;
}

// ---- 10007e10 sub_10007E10
int __cdecl sub_10007E10(int a1)
{
  int v1; // eax

  v1 = sub_10007B30(a1);
  return v1 != 0 ? v1 : 0;
}

// ---- 10007e30 sub_10007E30
int __cdecl sub_10007E30(unsigned int a1, _BYTE *a2)
{
  unsigned int v2; // eax
  int v3; // edx
  int i; // esi
  int *v5; // ecx
  unsigned int v6; // edi
  int result; // eax

  v2 = a1;
  v3 = 0;
  for ( i = 11; v2 <= dword_10023144; ++v3 )
  {
    if ( v3 >= 10 )
      break;
    v2 *= 2;
  }
  if ( v2 <= dword_10023170 )
  {
    v5 = &dword_10023170;
    do
    {
      if ( (int)v5 <= (int)&dword_10023144 )
        break;
      v6 = *--v5;
      --i;
    }
    while ( v2 <= v6 );
  }
  result = 12 * v3 - i + 9;
  if ( result > 127 )
  {
    result = 127;
LABEL_10:
    *a2 = result;
    return result;
  }
  if ( result >= 0 )
    goto LABEL_10;
  *a2 = 0;
  return 0;
}

// ---- 10007ea0 sub_10007EA0
__int64 sub_10007EA0()
{
  char frame_[8] __attribute__((aligned(8)));
#define v3 (*(double *)(frame_ + 0))
  int v0; // esi
  double v1; // st7
  __int64 result; // rax


  v3 = (double)*(_WORD *)(dword_10023188 + 14);
  v0 = 0;
  v1 = (double)sub_100072B0() * 0.00002267573696145125 * (44000.0 / v3);
  do
  {
    result = (__int64)((double)(unsigned int)(&dword_10020150)[v0] * v1 + 0.5);
    (&dword_10023144)[v0++] = result;
  }
  while ( v0 < 12 );
  return result;
}
#undef v3


// ---- 10007f20 sub_10007F20
int sub_10007F20()
{
  int v0; // esi
  int i; // ebx
  int v2; // eax
  int v3; // eax
  int v5; // [esp-Ch] [ebp-14h]
  int v6; // [esp-8h] [ebp-10h]

  v0 = 0;
  for ( i = dword_10023180 - 1; v0 < i; ++v0 )
  {
    v5 = sub_100083B0(v0 + 1) - 10;
    v2 = sub_100083B0(v0);
    sub_10007B90(v2, v5, 0);
  }
  v6 = *(int *)(dword_10023188 + 8);
  v3 = sub_100083B0(v0);
  return sub_10007B90(v3, v6, 0);
}

// ---- 10007f80 sub_10007F80
__int64 sub_10007F80()
{
  char frame_[72] __attribute__((aligned(8)));
#define v11 (*(int *)(frame_ + 4))
#define v12 (*(int *)(frame_ + 8))
#define v13 (*(int *)(frame_ + 12))
#define v14 (*(int *)(frame_ + 16))
#define v15 (*(int *)(frame_ + 20))
#define v16 (*(unsigned int *)(frame_ + 24))
#define v17 (*(int *)(frame_ + 28))
#define v18 (*(int *)(frame_ + 32))
#define v19 (*(int *)(frame_ + 36))
#define v20 (*(int *)(frame_ + 40))
#define v21 (*(int *)(frame_ + 44))
#define v22 (*(int *)(frame_ + 48))
#define v23 (*(int *)(frame_ + 52))
#define v24 (*(double *)(frame_ + 56))
#define v25 (*(double *)(frame_ + 64))
  int v0; // ebx
  int v1; // eax
  int v2; // esi
  int v3; // edi
  int v4; // esi
  int v5; // ebp
  int v6; // eax
  int v7; // edx
  unsigned int v8; // edx
  bool v9; // cf
















  v11 = sub_100072B0();
  v25 = (double)v11 * 50.0;
  v22 = 16 * v11 / 440;
  LODWORD(v25) = (__int64)(v25 / (double)sub_10006CF0());
  v24 = (double)v11 * 704.0;
  v21 = sub_10006CF0();
  v23 = (__int64)(v24 / (double)v21);
  if ( (_BYTE)byte_1002318C > 9u )
    v18 = (&dword_10020128)[0];
  else
    v18 = (&dword_10020128)[byte_1002318C];
  v0 = 0;
  v11 = 0;
  v12 = (int)sub_100083D0(0) >> 4;
  v17 = sub_100083B0(0);
  v1 = 1;
  v13 = 0;
  v21 = 1;
  if ( (unsigned int)dword_10023180 > 1 )
  {
    while ( 1 )
    {
      v2 = sub_100083B0(v1);
      v3 = 0;
      v14 = v2;
      v16 = 0;
      v20 = 0;
      v19 = 0;
      if ( v12 >= v2 )
        goto LABEL_35;
      while ( v11 + 1 < dword_10023178 )
      {
        if ( (int)sub_100083F0(v11) > 0 )
        {
          v3 = 0;
          v4 = sub_100083D0(v11);
          LODWORD(v24) = v12 - (v4 >> 4);
          v15 = v4;
          v5 = v4;
          while ( sub_10008410(v11) != 0 )
          {
            if ( (int)sub_100083F0(v11) <= 0 || v4 == v23 || v4 >= (v18 * v5) >> 8 || v15 >= (v18 * v4) >> 8 )
              break;
            v3 += v4;
            ++v0;
            v6 = sub_100083D0(v11 + 1);
            v7 = v12;
            if ( 16 * (v14 - v12) - v6 <= 0 && v6 - 16 * (v14 - v12) > v4 >> 1 )
              goto LABEL_24;
            if ( sub_10008290(&v11, &v12) != 0 )
            {
              v4 = sub_100083D0(v11);
              if ( v15 < v4 )
                v15 = v4;
              if ( v5 > v4 )
                v5 = v4;
            }
          }
          v7 = v12;
LABEL_24:
          if ( v7 != 0 && v7 - 1 > SLODWORD(v24) )
          {
            v8 = v7 - LODWORD(v24) - 1;
            if ( v16 < v8 )
            {
              v16 = v8;
              v20 = v3;
              v19 = v0;
            }
          }
          v2 = v14;
        }
        sub_10008290(&v11, &v12);
        if ( v12 >= v2 )
        {
          v0 = 0;
          break;
        }
        v0 = 0;
      }
      if ( v19 == 0 || v16 < LODWORD(v25) )
        break;
      v13 = v20 / v19;
LABEL_38:
      sub_10007B90(v17, v2 - 10, v13);
      v1 = v21 + 1;
      v9 = v21 + 1 < (unsigned int)dword_10023180;
      v17 = v2;
      ++v21;
      if ( !v9 )
        goto LABEL_41;
    }
    if ( v3 > 0 )
    {
      if ( v13 == 0 )
        v13 = v3;
      goto LABEL_38;
    }
LABEL_35:
    v13 = v22;
    goto LABEL_38;
  }
  v2 = v14;
LABEL_41:
  sub_10007B90(v17, v2, v22);
  return sub_10007EA0();
}
#undef v11
#undef v12
#undef v13
#undef v14
#undef v15
#undef v16
#undef v17
#undef v18
#undef v19
#undef v20
#undef v21
#undef v22
#undef v23
#undef v24
#undef v25


// ---- 10008290 sub_10008290
int __cdecl sub_10008290(int *a1, int *a2)
{
  int v2; // edx
  int v3; // eax

  v2 = *a1 + 1;
  *a1 = v2;
  if ( (sub_100083D0(v2) & 0xFFFFFFF0) != 0 )
  {
LABEL_4:
    *a2 += (int)sub_100083D0(*a1) >> 4;
    return 1;
  }
  else
  {
    while ( 1 )
    {
      v3 = *a1;
      if ( *a1 >= dword_10023178 - 1 )
        break;
      *a1 = v3 + 1;
      if ( (sub_100083D0(v3 + 1) & 0xFFFFFFF0) != 0 )
        goto LABEL_4;
    }
    *a2 = -1;
    return 0;
  }
}

// ---- 10008360 sub_10008360
int sub_10008360()
{
  int v1; // ebx
  int v2; // esi
  int v3; // edi
  _WORD v4; // ax
  int *v5; // ecx

  if ( dword_10023190 == 0 )
    return 0;
  v1 = dword_10023180;
  v2 = 0;
  if ( dword_10023180 > 0 )
  {
    v3 = 0;
    do
    {
      v4 = sub_10007E10(v2);
      v5 = ((int *)(uintptr_t)*(unsigned *)(v3 + dword_10023190 + 8));
      v3 += 12;
      ++v2;
      *v5 |= v4 << 16;
    }
    while ( v2 < v1 );
  }
  return 1;
}

// ---- 100083b0 sub_100083B0
int __cdecl sub_100083B0(int a1)
{
  return *(_DWORD *)(dword_10023190 + 12 * a1 + 4) >> 4;
}

// ---- 100083d0 sub_100083D0
int __cdecl sub_100083D0(int a1)
{
  int result; // eax

  result = dword_10023140;
  if ( dword_10023140 != 0 )
    return *(_WORD *)(dword_10023140 + 4 * a1);
  return result;
}

// ---- 100083f0 sub_100083F0
unsigned int __cdecl sub_100083F0(int a1)
{
  unsigned int result; // eax

  result = dword_10023140;
  if ( dword_10023140 != 0 )
  {
    LOWORD(result) = *(_WORD *)(dword_10023140 + 4 * a1 + 2);
    return (result >> 3) & 0x3F;
  }
  return result;
}

// ---- 10008410 sub_10008410
int __cdecl sub_10008410(int a1)
{
  int result; // eax

  result = dword_10023140;
  if ( dword_10023140 != 0 )
    return *(_BYTE *)(dword_10023140 + 4 * a1 + 2) & 7;
  return result;
}

// ---- 10008430 sub_10008430
void sub_10008430()
{
  _DWORD *v0; // ebx
  int v1; // eax
  int v2; // ecx
  int v3; // esi
  unsigned int v4; // eax
  int v5; // esi
  int v6; // edi
  signed int v7; // ebp
  int v8; // esi
  int v9; // edx
  int v10; // eax
  int i; // edx
  int v12; // ecx

  v0 = (_DWORD *)dword_10023190;
  if ( dword_10023190 != 0 )
  {
    v1 = sub_10006E60(5);
    v2 = *(_DWORD *)(v1 + 4);
    v3 = v1 + 8;
    dword_10023178 = *(_DWORD *)(v2 + v1);
    dword_10023140 = v2 + v1 + 4;
    v4 = *(_DWORD *)(v1 + 8);
    v5 = v3 + 4;
    v6 = v4 & 7;
    v7 = HIWORD(v4);
    if ( sub_10006CA0() == 4 )
      v6 = 1;
    v8 = v5 + 4 * ((v6 + 1) >> 1);
    v9 = 3 * v6 * sub_10006C90();
    v10 = 0;
    for ( i = 4 * v9 + 8; v10 < v7; ++v10 )
    {
      v12 = *(_DWORD *)(v8 + 4);
      if ( (*(_BYTE *)v8 & 4) != 0 )
      {
        *v0 = v10;
        v0[1] = v12;
        v0[2] = v8;
        v0 += 3;
      }
      v8 += i;
    }
  }
}

// ---- 100084c0 sub_100084C0
int sub_100084C0()
{
  return dword_10023198;
}

// ---- 100084d0 sub_100084D0
int __cdecl sub_100084D0(char a1)
{
  *(_BYTE *)(dword_10023198 + dword_1002329C) = a1;
  return ++dword_10023198;
}

// ---- 100084f0 sub_100084F0
char __cdecl sub_100084F0(int a1, char a2)
{
  *(_BYTE *)(dword_1002329C + a1) = a2;
  return a2;
}

// ---- 10008510 sub_10008510
int __cdecl sub_10008510(__int16 a1)
{
  sub_100084D0(SHIBYTE(a1));
  return sub_100084D0(a1);
}

// ---- 10008530 sub_10008530
int __cdecl sub_10008530(int a1)
{
  sub_100084D0(SBYTE2(a1));
  sub_100084D0(SBYTE1(a1));
  return sub_100084D0(a1);
}

// ---- 10008560 sub_10008560
int __cdecl sub_10008560(int a1)
{
  sub_100084D0(SHIBYTE(a1));
  sub_100084D0(SBYTE2(a1));
  sub_100084D0(SBYTE1(a1));
  return sub_100084D0(a1);
}

// ---- 100085a0 sub_100085A0
char __cdecl sub_100085A0(int a1, int a2)
{
  sub_100084F0(a1, SHIBYTE(a2));
  sub_100084F0(a1 + 1, SBYTE2(a2));
  sub_100084F0(a1 + 2, SBYTE1(a2));
  return sub_100084F0(a1 + 3, a2);
}

// ---- 100085f0 sub_100085F0
int __cdecl sub_100085F0(unsigned int a1)
{
  unsigned int v1; // ebx
  unsigned int i; // eax
  unsigned int v3; // ebx
  int result; // eax

  v1 = a1 & 0x7F;
  for ( i = a1 >> 7; i != 0; i >>= 7 )
  {
    v3 = v1 << 8;
    LOBYTE(v3) = v3 | 0x80;
    v1 = (i & 0x7F) + v3;
  }
  for ( result = sub_100084D0(v1); (v1 & 0x80u) != 0; result = sub_100084D0(v1) )
    v1 >>= 8;
  return result;
}

// ---- 10008640 sub_10008640
int sub_10008640()
{
  sub_100084D0(77);
  sub_100084D0(84);
  sub_100084D0(104);
  sub_100084D0(100);
  sub_10008560(6);
  sub_10008510(0);
  sub_10008510(1);
  return sub_10008510(*(_WORD *)(dword_100232A0 + 24));
}

// ---- 10008690 sub_10008690
int sub_10008690()
{
  int v0; // eax
  int v1; // esi
  int v2; // eax
  int v3; // eax
  void *v5; // [esp-8h] [ebp-8h]
  char *v6; // [esp-4h] [ebp-4h]

  (&byte_1002319C)[0] = 0;
  sub_100089F0(&byte_1002319C, aA0);
  sub_10008780(*(char *)dword_100232A0);
  if ( sub_10006D00() )
    v6 = aSt;
  else
    v6 = aMo;
  v0 = sub_10008A10(&byte_1002319C);
  sub_100089F0(&(&byte_1002319C)[v0], v6);
  sub_10008780(*(char *)(dword_100232A0 + 16));
  v1 = 10 * *(char *)(dword_100232A0 + 1);
  if ( v1 >= 100 )
    v5 = &unk_10020180;
  else
    v5 = &unk_10020184;
  v2 = sub_10008A10(&byte_1002319C);
  sub_100089F0(&(&byte_1002319C)[v2], v5);
  sub_10008780(v1);
  v3 = sub_10008A10(&byte_1002319C);
  sub_100089F0(&(&byte_1002319C)[v3], &unk_10020180);
  sub_10008780(*(_WORD *)(dword_100232A0 + 14));
  sub_100084D0(0);
  return sub_100087C0(127);
}

// ---- 10008780 sub_10008780
int __cdecl sub_10008780(int a1)
{
  char frame_[16] __attribute__((aligned(8)));
#define v3 ((_BYTE *)(frame_ + 4))
  int v1; // eax


  sub_10008990(a1, v3);
  v1 = sub_10008A10(&byte_1002319C);
  return sub_100089F0(&(&byte_1002319C)[v1], v3);
}
#undef v3


// ---- 100087c0 sub_100087C0
int __cdecl sub_100087C0(char a1)
{
  signed int v1; // edi
  int result; // eax
  signed int i; // esi

  sub_100084D0(255);
  sub_100084D0(a1);
  v1 = sub_10008A10(&byte_1002319C);
  result = sub_100085F0(v1);
  for ( i = 0; i < v1; ++i )
    result = sub_100084D0((&byte_1002319C)[i]);
  return result;
}

// ---- 10008810 sub_10008810
int __cdecl sub_10008810(int a1)
{
  char frame_[16] __attribute__((aligned(8)));
#define v3 ((_BYTE *)(frame_ + 4))
  int v1; // eax


  (&byte_1002319C)[0] = 0;
  sub_100089F0(&byte_1002319C, aSn);
  sub_10008990(a1, v3);
  v1 = sub_10008A10(&byte_1002319C);
  sub_100089F0(&(&byte_1002319C)[v1], v3);
  return sub_100087C0(7);
}
#undef v3


// ---- 10008870 sub_10008870
int sub_10008870()
{
  (&byte_1002319C)[0] = 0;
  sub_100089F0(&byte_1002319C, aFb);
  return sub_100087C0(6);
}

// ---- 100088a0 sub_100088A0
int sub_100088A0()
{
  (&byte_1002319C)[0] = 0;
  sub_100089F0(&byte_1002319C, aLb);
  return sub_100087C0(6);
}

// ---- 100088d0 sub_100088D0
BOOL __cdecl sub_100088D0(int a1, int a2)
{
  dword_100232A0 = a1;
  dword_10023198 = 0;
  dword_10023194 = a2 + 20 * (*(int *)(a1 + 44) + 1000);
  dword_1002329C = sub_100059E0(dword_10023194);
  return dword_1002329C != 0;
}

// ---- 10008920 sub_10008920
int (__cdecl *sub_10008920())(int)
{
  int (__cdecl *result)(int); // eax

  result = (int (__cdecl *)(int))dword_1002329C;
  if ( dword_1002329C != 0 )
  {
    result = sub_10005A20(dword_1002329C);
    dword_1002329C = 0;
  }
  return result;
}

// ---- 10008940 sub_10008940
BOOL sub_10008940()
{
  return dword_10023198 <= dword_10023194;
}

// ---- 10008960 sub_10008960
int __cdecl sub_10008960(_WORD *a1, unsigned int a2)
{
  int result; // eax
  unsigned int i; // edx
  __int16 v5; // si

  result = dword_1002329C;
  if ( dword_1002329C != 0 )
  {
    for ( i = a2 >> 1; i != 0; --i )
    {
      v5 = *(_WORD *)result;
      result += 2;
      *a1++ = v5;
    }
    return 1;
  }
  return result;
}

// ---- 10008990 sub_10008990
int __cdecl sub_10008990(int a1, int a2)
{
  int v3; // edi
  int result; // eax
  int v5; // ecx
  char v6; // dl

  v3 = 0;
  do
  {
    *(_BYTE *)(v3 + a2) = a1 % 10 + 48;
    ++v3;
    a1 /= 10;
  }
  while ( a1 > 0 );
  result = v3 - 1;
  v5 = 0;
  for ( *(_BYTE *)(v3 + a2) = 0; v5 < result; --result )
  {
    v6 = *(_BYTE *)(result + a2);
    *(_BYTE *)(result + a2) = *(_BYTE *)(v5 + a2);
    *(_BYTE *)(v5 + a2) = v6;
    ++v5;
  }
  return result;
}

// ---- 100089f0 sub_100089F0
char __cdecl sub_100089F0(char *a1, char *a2)
{
  char *v2; // ecx
  char result; // al
  char *v4; // edx

  v2 = a1 + 1;
  result = *a2;
  v4 = a2 + 1;
  for ( *a1 = *a2; result != 0; ++v4 )
  {
    result = *v4;
    *v2++ = *v4;
  }
  return result;
}

// ---- 10008a10 sub_10008A10
int __cdecl sub_10008A10(_BYTE *a1)
{
  int result; // eax
  char *v2; // ecx
  char v3; // dl

  result = 0;
  v2 = a1 + 1;
  if ( *a1 != 0 )
  {
    do
    {
      v3 = *v2;
      ++result;
      ++v2;
    }
    while ( v3 != 0 );
  }
  return result;
}

// ---- 10008ae0 sub_10008AE0
int __cdecl sub_10008AE0(unsigned int a1)
{
  int v1; // ecx
  int v2; // edx

  if ( a1 > 1 )
    return -67;
  v1 = (&dword_100201D8)[a1];
  v2 = (&dword_100201E0)[a1];
  dword_100201E8 = a1;
  dword_100232A4 = v1;
  dword_100232A8 = v2;
  return 0;
}

// ---- 10008c30 sub_10008C30
int __cdecl sub_10008C30(int a1, int a2)
{
  dword_10029734 = a1;
  dword_100296EC = a2;
  dword_100296E4 = 1;
  dword_100232BC = 1;
  return 1;
}

// ---- 10008c70 sub_10008C70
int __cdecl sub_10008C70(int a1, int a2, int a3, int a4)
{
  int result; // eax

  dword_10029700 = a1;
  dword_10035774 = 0;
  dword_10035778 = 0;
  dword_100296E0 = 0;
  byte_10029714 = 0;
  byte_1002972C = 0;
  dword_1002F74C = 2;
  dword_10035768 = a2;
  dword_1002F738 = a3;
  dword_1002F750 = a4;
  dword_10035764 = 1;
  dword_100232B4 = 0;
  dword_10065C90 = 200;
  dword_10065CA8 = 22;
  dword_10065CAC = 2000;
  dword_10065C94 = sub_1000D3B0(0, 10);
  dword_10065CA4 = sub_1000D3B0(98304, 10);
  result = sub_1000D3B0(65536000, 10000);
  dword_100296E4 = 0;
  dword_10065C80 = result;
  dword_10065CB4 = 10;
  dword_100232BC = 1;
  return result;
}

// ---- 10008d40 sub_10008D40
int (__cdecl *sub_10008D40())(int)
{
  int *v0; // esi
  int *v1; // edi
  int (__cdecl *result)(int); // eax

  v0 = (int *)dword_1003575C;
  if ( dword_1003575C != 0 )
  {
    do
    {
      v1 = (int *)v0[1];
      sub_10005A20(*v0);
      result = sub_10005A20((int)v0);
      v0 = v1;
    }
    while ( v1 != nullptr );
    dword_1003575C = 0;
  }
  else
  {
    dword_1003575C = 0;
  }
  return result;
}

// ---- 10008d80 sub_10008D80
int __cdecl sub_10008D80(int a1)
{
  char frame_[16] __attribute__((aligned(8)));
#define v39 (*(int *)(frame_ + 4))
#define v40 (*(int *)(frame_ + 8))
#define v41 (*(int *)(frame_ + 12))
  int v1; // ebx
  int v3; // ebp
  int v4; // esi
  int v5; // ecx
  _DWORD *v6; // edx
  unsigned int v7; // ecx
  _WORD *v8; // edi
  int v9; // ecx
  int v10; // ecx
  int v11; // eax
  int v12; // eax
  int v13; // eax
  int v14; // ecx
  int v15; // edi
  int v16; // esi
  double *v17; // edx
  int v18; // ecx
  int v19; // ebp
  int v20; // eax
  int v21; // eax
  int v22; // ebx
  int v23; // edi
  int v24; // eax
  int v25; // esi
  int v26; // eax
  int v27; // eax
  int v28; // esi
  int v29; // eax
  int v30; // eax
  int v31; // ecx
  int v32; // eax
  int v33; // esi
  int v34; // eax
  int v35; // ecx
  int v36; // eax
  int v37; // edx
  int v38; // ecx




  v1 = 0;
  if ( (int)sub_10009430(a1) <= 0 )
    return -1;
  byte_10029714 = 0;
  if ( (*(_DWORD *)(dword_1002F750 + 4 * dword_1002F738 - 4) & 0x7FFFFFFF) != 16 * dword_10029700 )
    return -4;
  v3 = dword_100232C8;
  dword_100296E0 = -dword_100232C8;
  dword_10029728 = dword_10035C44 >> 12;
  v4 = -dword_100232C8 & 3;
  if ( v4 == 0 )
    v4 = 4;
  v5 = 0;
  if ( dword_100232C8 > 0 )
  {
    v6 = &unk_10029738;
    v7 = (unsigned int)dword_100232C8 >> 1;
    memset(&unk_100232D8, 0, 4 * ((unsigned int)dword_100232C8 >> 1));
    v8 = (_WORD *)((char *)&unk_100232D8 + 4 * v7);
    v9 = v3 & 1;
    v41 = v3;
    while ( v9 != 0 )
    {
      *v8++ = 0;
      --v9;
    }
    v5 = v3;
    do
    {
      if ( v4 >= 4 )
      {
        v4 = 0;
        *v6 = 0;
        v6[1] = 0;
        v6 += 2;
      }
      ++v4;
      --v41;
    }
    while ( v41 != 0 );
  }
  if ( a1 == 1 )
    dword_100296F8 += 2;
  dword_100232D0 = 0;
  if ( (unsigned int)(dword_10029700 + v3) < 0x3000 )
  {
    dword_100232D0 = 1;
    v1 = 12288 - v3 - dword_10029700;
  }
  sub_1000A4C0(v5, 12288 - v1, 0);
  v10 = dword_100232D0;
  v11 = 16 * dword_100232C8;
  dword_100294D8 = 16 * dword_100232C8;
  for ( dword_100232CC = 16 * dword_100232C8; dword_100232D0 < 2; v10 = dword_100232D0 )
  {
    if ( v10 <= 1 )
      dword_10029724 = sub_10009800();
    v12 = sub_10009830(&v41);
    dword_100296FC = v12;
    if ( v12 == -3 )
      return dword_1002F74C;
    if ( dword_10035778 == 0 )
      return -2;
    v13 = (v12 >> 16) - 1;
    LOBYTE(v13) = v13 & 0xFC;
    v14 = (v13 + 4) >> 2;
    if ( *(double *)dword_10035778 >= 0.0 )
      v15 = 1;
    else
      v15 = -1;
    v16 = 0;
    v40 = v15;
    if ( v14 > 1 )
    {
      v17 = (double *)(dword_10035778 + 8);
      v18 = v14 - 1;
      do
      {
        if ( (double)v40 * *v17 < 0.0 )
        {
          ++v16;
          v15 = -v15;
          v40 = v15;
        }
        ++v17;
        --v18;
      }
      while ( v18 != 0 );
    }
    v19 = ((v16 - 1) >> 1) + 1;
    if ( dword_100232D0 == 2 )
    {
      v11 = dword_100232CC;
      break;
    }
    dword_10029730 = dword_100294D8;
    v20 = sub_1000C6F0(v41);
    nullsub_2(dword_10029730 - (dword_100296FC >> 12), dword_100296FC, dword_100296FC >> 16, v20);
    v21 = sub_1000CDB0(dword_10029730, v41);
    v39 = v21;
    if ( v21 == 0 )
      return -3;
    v22 = v21;
    v23 = v21;
    if ( sub_10009E80(v41, &v39) != 0 )
      return -3;
    sub_100097D0(dword_10029730);
    a1 = dword_100296FC;
    v24 = dword_100294D8 + (dword_100296FC >> 12);
    dword_100232CC = v24;
    if ( v24 >= dword_10029724 && dword_100232D0 == 1 )
    {
LABEL_37:
      dword_100232D0 = 2;
      goto LABEL_61;
    }
    if ( v24 >= 16 * (12288 - dword_100232C8) || v24 >= dword_10029724 + 32 * dword_100232C8 )
    {
      if ( sub_1000C940(v24, 1) == -3 )
        return -3;
      if ( dword_100232D0 == 2 )
        goto LABEL_60;
      v24 = dword_100232CC;
      if ( dword_10029724 <= dword_100232CC )
        goto LABEL_61;
    }
    v25 = sub_1000CE00(v24, &a1);
    if ( dword_1002970C > v25 )
    {
      while ( a1 >> 16 >= dword_100296F4 && a1 >> 16 <= dword_100232C8 )
      {
        if ( byte_1002972C != 0 )
          return 0;
        sub_100097D0(dword_100232CC);
        v23 = sub_1000CDB0(dword_100232CC, v25);
        if ( v39 == 0 )
          v39 = v23;
        if ( v23 == 0 )
          return -3;
        if ( *(_DWORD *)(v22 + 4) + 110592 < *(_DWORD *)(v23 + 4) )
        {
          sub_1000B350(v22);
          v22 = v23;
          dword_100232CC = sub_100097E0(*(_DWORD *)(v23 + 4));
        }
        v26 = sub_1000C6F0(v25);
        nullsub_2(dword_100232CC - (a1 >> 12), a1, a1 >> 16, v26);
        dword_100232CC += a1 >> 12;
        v24 = dword_100232CC;
        if ( dword_100232CC >= dword_10029724 && dword_100232D0 == 1 )
          goto LABEL_37;
        sub_100097D0(dword_100232CC);
        v24 = dword_100232CC;
        if ( dword_100232CC >= 16 * (12288 - dword_100232C8) || dword_100232CC >= dword_10029724 + 32 * dword_100232C8 )
        {
          if ( sub_1000C940(dword_100232CC, 1) == -3 )
            return -3;
          v24 = dword_100232CC;
          if ( dword_10029724 <= dword_100232CC || dword_100232D0 == 2 )
            goto LABEL_61;
        }
        v25 = sub_1000CE00(v24, &a1);
        if ( dword_1002970C <= v25 )
          break;
      }
    }
LABEL_60:
    v24 = dword_100232CC;
LABEL_61:
    sub_100097D0(v24);
    v27 = v39;
    if ( v39 == 0 )
    {
      v27 = v23;
      v39 = v23;
    }
    v28 = *(_DWORD *)(v27 + 8);
    v29 = sub_1000A620(v27, v23, v19);
    a1 = v29;
    if ( v29 < 0 )
      return -3;
    if ( v29 != 0 )
    {
      v30 = sub_1000B060(v28);
      if ( v30 == -3 )
        return -3;
      if ( v30 == 0 )
      {
        if ( v28 == 0
          || (v31 = *(_DWORD *)(v28 + 8)) == 0
          || (v32 = (*(_DWORD *)(v28 + 4) - *(_DWORD *)(v31 + 4)) << 12) > dword_100232C8 << 16 )
        {
          v32 = 0;
        }
        if ( sub_1000BE20(dword_10035758, dword_1002F744, v32, a1) != 0 )
          return -3;
      }
      v11 = dword_100232CC;
      dword_100294D8 = dword_100232CC;
    }
    else
    {
      sub_1000D130(dword_1002F73C, *(_DWORD *)(v39 + 4));
      dword_100294D8 = dword_100232CC;
      v11 = sub_100097E0(dword_10035758);
      dword_100232CC = v11;
    }
  }
  if ( v11 < 16 * (dword_10029700 - dword_100296E0) )
  {
    if ( dword_1002F73C != 0 && (v33 = *(_DWORD *)(dword_1002F73C + 8)) != 0 && *(_BYTE *)dword_1002F73C == 7 )
      v34 = sub_1000C1E0(
              v11,
              16 * (dword_10029700 - dword_100296E0),
              (*(_DWORD *)(dword_1002F73C + 4) - *(_DWORD *)(v33 + 4)) << 12,
              0);
    else
      v34 = sub_1000C1E0(v11, 16 * (dword_10029700 - dword_100296E0), dword_10035C44, dword_10035C44);
    if ( v34 != 0 )
      return -3;
  }
  if ( *(int *)(dword_10065CB0 + 4) > 0 && sub_1000CC60(0, 0, *(_BYTE *)dword_10065CB0) == 0 )
    return -3;
  sub_1000BB00();
  sub_1000BB60();
  if ( dword_100296E4 != 0 )
    sub_1000B6D0();
  sub_1000B250();
  v35 = *(_DWORD *)(dword_1002F73C + 4);
  v36 = *(_DWORD *)(dword_1002F750 + 4 * dword_1002F738 - 4) & 0x7FFFFFFF;
  if ( v35 < v36 )
  {
    v37 = *(_DWORD *)(dword_1002F73C + 8);
    if ( v37 != 0 )
    {
      v38 = 2 * v35 - *(_DWORD *)(v37 + 4);
      if ( v38 < v36 && sub_1000CC60(v38, 0, *(_BYTE *)dword_10065CB0) == 0 )
        return -3;
    }
    if ( sub_1000CC60(*(_DWORD *)(dword_1002F750 + 4 * dword_1002F738 - 4) & 0x7FFFFFFF, 0, 0) == 0 )
      return -3;
  }
  sub_1000BC80();
  return 1;
}
#undef v39
#undef v40
#undef v41


// ---- 10009430 sub_10009430
int __cdecl sub_10009430(int a1)
{
  int v1; // eax
  int v2; // eax
  int result; // eax
  _BYTE *v4; // ecx
  double *v5; // eax
  int v6; // ecx

  dword_10035C44 = sub_1000D3B0(44100, 1000) << 16;
  word_10065C84 = 0;
  dword_10065C9C = 22937;
  dword_10065C88 = 42598;
  dword_100296F0 = sub_10009740(dword_10065CB4);
  dword_100232D4 = sub_1000C6E0(dword_10065CA4);
  dword_1002970C = sub_1000C6E0(dword_10065C94);
  dword_10035760 = sub_1000C6E0(0x4000);
  dword_100296F4 = sub_1000D3B0(44100, dword_10065CAC);
  v1 = sub_1000D3B0(44100, dword_10065CA8);
  dword_100232C8 = v1;
  if ( v1 > 2047 )
  {
    dword_100232C8 = 2047;
    sub_1000D3B0(44100, 2047);
    v1 = dword_100232C8;
  }
  if ( dword_10029700 < (unsigned int)v1 )
  {
    dword_10065CA8 = sub_1000D3B0(44100, (unsigned int)dword_10029700 >> 1);
    v1 = sub_1000D3B0(44100, dword_10065CA8);
    dword_100232C8 = v1;
  }
  dword_10029704 = sub_1000D3B0(12 * v1, 5);
  v2 = 0;
  dword_10029710 = 0;
  if ( (*(_DWORD *)dword_1002F750 & 0x7FFFFFFF) == 0 )
  {
    do
      dword_10029710 = ++v2;
    while ( (*(_DWORD *)(dword_1002F750 + 4 * v2) & 0x7FFFFFFF) == 0 );
  }
  dword_1002F740 = 0;
  dword_100296F8 = dword_10035768;
  sub_10009750();
  dword_10065C8C = 0;
  dword_10065CB0 = 0;
  dword_1002F73C = 0;
  dword_1003575C = 0;
  dword_100232B0 = 0;
  dword_1002F748 = 0;
  dword_100296E8 = (__int64)((double)dword_100201F0 * 0.02 * (double)(unsigned int)dword_10029700 * 0.0625);
  dword_1003575C = sub_100059E0(8);
  if ( dword_1003575C == 0 )
    return -1;
  *(_DWORD *)dword_1003575C = sub_100059E0(16 * dword_100296E8);
  if ( *(_DWORD *)dword_1003575C == 0 )
    return -1;
  *(_DWORD *)(dword_1003575C + 4) = 0;
  v4 = &unk_1001D350;
  dword_100232B0 = *(_DWORD *)dword_1003575C;
  if ( dword_10065CAC <= 3000 )
    v4 = &unk_1001D3E8;
  dword_100232C0 = (int)v4;
  if ( dword_10035764 != 0 )
  {
    sub_1000A100((double)dword_10065CA8);
  }
  else
  {
    v5 = &dbl_100294E0;
    v6 = v4 - (_BYTE *)&dbl_100294E0;
    do
    {
      *(_DWORD *)v5 = *(_DWORD *)((char *)v5 + v6);
      *((_DWORD *)v5 + 1) = *(_DWORD *)((char *)v5 + v6 + 4);
      ++v5;
    }
    while ( (int)v5 < (int)&dbl_10029578 );
    memset(&dbl_10029578, 0, 360);
  }
  result = 2;
  switch ( a1 )
  {
    case 0:
      dword_100232C4 = (int)LOWFN(sub_1000A3D0);
      goto LABEL_23;
    case 1:
      dword_100232C4 = (int)LOWFN(sub_1000A390);
LABEL_23:
      dword_10029708 = (int)LOWFN(sub_1000A410);
      goto LABEL_24;
    case 2:
      dword_100232C4 = (int)LOWFN(sub_1000A310);
      dword_10029708 = (int)LOWFN(sub_1000A410);
      dword_10029718 = (int)LOWFN(sub_1000A430);
      dword_1002971C = 1;
      return result;
    case 3:
      dword_100232C4 = (int)LOWFN(sub_1000A350);
      dword_10029708 = (int)LOWFN(sub_1000A420);
LABEL_24:
      dword_10029718 = (int)LOWFN(sub_1000A490);
      dword_1002971C = 2;
      break;
    default:
      return result;
  }
  return result;
}

// ---- 10009740 sub_10009740
int __cdecl sub_10009740(int a1)
{
  return (32 * a1 * 32 * a1) >> 8;
}

// ---- 10009750 sub_10009750
unsigned int sub_10009750()
{
  signed int v0; // esi
  int v1; // edi
  unsigned int result; // eax
  int v3; // ecx

  v0 = ((dword_100296F4 - 1) & 0xFFFFFFFC) + 4;
  v1 = 2 * v0;
  result = sub_1000D3B0(v0, 12) & 0xFFFFFFFC;
  if ( result == 0 )
    result = 4;
  (&dword_100292D8)[0] = v0;
  dword_1003577C = 1;
  do
  {
    v0 += result;
    if ( v0 > v1 )
    {
      v1 = 2 * v0;
      result = sub_1000D3B0(v0, 12) & 0xFFFFFFFC;
      if ( result == 0 )
        result = 4;
    }
    if ( v0 >= dword_100232C8 )
      break;
    v3 = dword_1003577C;
    (&dword_100292D8)[dword_1003577C] = v0;
    dword_1003577C = v3 + 1;
  }
  while ( v3 + 1 < 128 );
  return result;
}

// ---- 100097d0 sub_100097D0
int __cdecl sub_100097D0(int a1)
{
  return a1 + 16 * dword_100296E0;
}

// ---- 100097e0 sub_100097E0
int __cdecl sub_100097E0(int a1)
{
  return a1 - 16 * dword_100296E0;
}

// ---- 10009800 sub_10009800
int sub_10009800()
{
  int i; // eax

  for ( i = dword_10029710; *(int *)(dword_1002F750 + 4 * i) < 0; dword_10029710 = i )
    ++i;
  return sub_100097E0(*(int *)(dword_1002F750 + 4 * i));
}

// ---- 10009830 sub_10009830
int __cdecl sub_10009830(int a1)
{
  BOOL v1; // edi
  int v2; // eax
  int v3; // esi
  int v4; // eax
  int v5; // ecx
  int v6; // ecx
  int v7; // eax
  int v8; // eax
  int v9; // esi
  int v11; // [esp-8h] [ebp-14h]
  int v12; // [esp-8h] [ebp-14h]
  int v13; // [esp-4h] [ebp-10h]

  v1 = sub_100097D0(dword_100294D8) < 16 * dword_100232C8;
  do
  {
    while ( 2 )
    {
      v2 = dword_10065C90;
      while ( 1 )
      {
        if ( v1 )
          dword_100294D8 += 16 * (dword_100232C8 + 1);
        else
          dword_100294D8 += 16 * v2;
        v3 = sub_100097D0(dword_100294D8);
        v4 = dword_100294D8;
        if ( dword_100294D8 >= 16 * (12288 - dword_100232C8) || 16 * dword_10029700 <= v3 )
        {
          if ( sub_1000C940(dword_100294D8, 0) == -3 )
            return -3;
          if ( dword_100232D0 == 2 )
            return 1;
          v4 = dword_100294D8;
        }
        dword_10035774 = (int)&unk_100232D8 + 2 * ((v4 + 8) >> 4);
        dword_10035778 = (int)&unk_10029738 + 8 * (((v4 >> 2) + 8) >> 4);
        if ( sub_10009B90() == 0 )
          break;
        if ( v1 )
        {
          LOWORD(v5) = word_10065C84;
          if ( sub_1000CDE0(v3, 0x8000, v5) == 0 )
            return -3;
        }
        else
        {
          if ( dword_1002F73C != 0 && (v6 = *(int *)(dword_1002F73C + 8)) != 0 && *(_BYTE *)dword_1002F73C == 7 )
          {
            v11 = (*(int *)(dword_1002F73C + 4) - *(int *)(v6 + 4)) << 12;
            v7 = sub_100097D0(dword_100232CC);
            sub_1000BE20(v7, v3, v11, 0);
          }
          else
          {
            v13 = word_10065C84;
            v12 = dword_10029728;
            v8 = sub_100097D0(dword_100232CC);
            sub_1000BD50(v8, v3, v12, v13);
          }
          v1 = true;
        }
        v2 = dword_10065C90;
        dword_100232CC = dword_100294D8 + 16 * dword_10065C90;
      }
      v1 = false;
      v9 = sub_10009C20(a1);
      if ( v9 <= 0 )
      {
        sub_100097D0(dword_100294D8);
        continue;
      }
      break;
    }
    sub_100097D0(dword_100294D8);
    dword_100294D8 += 16 * sub_10009A70(v9);
    dword_10035778 = (int)&unk_10029738 + 8 * (dword_100294D8 >> 6);
  }
  while ( sub_100097D0(dword_100294D8) > 16 * dword_10029700 );
  sub_100097D0(dword_100294D8);
  return sub_10009D80(a1, v9);
}

// ---- 10009a70 sub_10009A70
int __cdecl sub_10009A70(int a1)
{
  char frame_[16] __attribute__((aligned(8)));
#define v11 (*(int *)(frame_ + 4))
#define v12 (*(double *)(frame_ + 8))
#define v13 (*(int *)(frame_ + 8))
  int v1; // edx
  double *v2; // esi
  double v3; // st7
  double *v4; // ecx
  double v5; // st7
  int v6; // edi
  int v7; // esi
  double v8; // st6
  double *v9; // edx
  int result; // eax




  v1 = 0;
  v12 = -1.0e10;
  v11 = -1;
  if ( a1 >> 2 > 0 )
  {
    v2 = (double *)dword_10035778;
    do
    {
      v3 = *v2;
      if ( v3 < 0.0 )
        v3 = v3 * -1.0;
      if ( v3 > v12 )
      {
        v12 = v3;
        v11 = v1;
      }
      ++v1;
      ++v2;
    }
    while ( v1 < a1 >> 2 );
  }
  v13 = 1;
  v4 = (double *)(dword_10035778 + 8 * v11);
  if ( *v4 <= 0.0 )
    v13 = -1;
  v5 = (double)v13;
  v6 = 0;
  v7 = 0;
  v8 = v5 * *v4;
  if ( v8 > 0.0 )
  {
    v9 = (double *)(dword_10035778 + 8 * v11);
    do
    {
      ++v9;
      ++v6;
    }
    while ( v5 * *v9 > 0.0 );
  }
  if ( v8 > 0.0 )
  {
    do
    {
      --v4;
      --v7;
    }
    while ( v5 * *v4 > 0.0 );
  }
  if ( v7 + v6 <= 0 )
    v7 = v6;
  for ( result = 4 * (v7 + v11); result >= a1; result -= a1 )
    ;
  for ( ; result < 0; result += a1 )
    ;
  return result;
}
#undef v11
#undef v12
#undef v13


// ---- 10009b90 sub_10009B90
BOOL sub_10009B90()
{
  __int16 *v0; // edx
  int v2; // esi
  int v3; // ecx
  int v4; // edi

  v0 = (__int16 *)(dword_10035774 - 2 * dword_100232C8);
  if ( dword_100294D8 > dword_10029724 - 16 * dword_100232C8 - 16 )
    return false;
  v2 = 2 * dword_100232C8;
  v3 = 0;
  v4 = 0;
  if ( 2 * dword_100232C8 > 0 )
  {
    while ( 1 )
    {
      v3 += ((*v0 * *v0) >> 8) + (((*v0 * *v0) >> 7) & 1);
      if ( v3 < 0 )
        break;
      ++v4;
      ++v0;
      if ( v4 >= v2 )
        return v3 <= dword_100296F0 * v2;
    }
    v3 = 0x7FFFFFFF;
  }
  return v3 <= dword_100296F0 * v2;
}

// ---- 10009c20 sub_10009C20
int __cdecl sub_10009C20(int *a1)
{
  char frame_[16] __attribute__((aligned(8)));
#define v12 (*(int *)(frame_ + 0))
#define v13 (*(int *)(frame_ + 4))
#define v14 (*(int *)(frame_ + 8))
#define v15 (*(int *)(frame_ + 12))
  int result; // eax
  int v2; // esi
  int v3; // edi
  int v4; // eax
  int v5; // ebp
  int v6; // ebx
  int v7; // eax
  int v8; // ebp
  int v9; // eax
  int *i; // [esp+4h] [ebp-14h]





  result = -1;
  v12 = 0;
  *a1 = dword_100232D4;
  v15 = -1;
  v14 = 0;
  if ( dword_1003577C > 0 )
  {
    for ( i = (int *)&dword_100292D8; ; ++i )
    {
      v2 = *i;
      v3 = sub_1000C520(dword_10035778, *i, *i, 1);
      if ( 2 * v3 > 0x8000 )
        break;
      if ( v12 == 1 )
        goto LABEL_6;
LABEL_18:
      if ( ++v14 >= dword_1003577C )
        return v15;
    }
    v12 = 1;
LABEL_6:
    if ( v3 < *a1 )
    {
      v4 = v2 >> 2;
      if ( v2 >> 2 > 64 )
        v4 = 64;
      v5 = 8 * v4;
      v13 = 3;
      v6 = 8 * v4;
      do
      {
        v7 = sub_1000C520(v6 + dword_10035778, v2, v2, 1);
        if ( v3 < v7 )
          v3 = v7;
        v6 += v5;
        --v13;
      }
      while ( v13 != 0 );
      if ( v3 < *a1 )
      {
        v8 = sub_1000C520(dword_10035778, v2, 2 * v2, 1);
        v9 = sub_1000C520(dword_10035778, v2, 3 * v2, 1);
        if ( v8 < 2 * v3 && v9 < 2 * v3 && sub_1000C390(dword_10035774, v2, v2, 1) <= dword_100232D4 )
        {
          v15 = v2;
          *a1 = v3;
        }
      }
    }
    goto LABEL_18;
  }
  return result;
}
#undef v12
#undef v13
#undef v14
#undef v15


// ---- 10009d80 sub_10009D80
int __cdecl sub_10009D80(int *a1, int a2)
{
  int v2; // esi
  int v3; // ebp
  int v4; // eax
  int v5; // edi
  int v6; // eax
  int v7; // edi
  int v8; // eax
  int v9; // eax
  int v11; // [esp-Ch] [ebp-20h]
  int v12; // [esp-8h] [ebp-1Ch]
  int v14; // [esp+1Ch] [ebp+8h]

  v2 = a2;
  v3 = (3 * a2) >> 1;
  v4 = (5 * a2) >> 3;
  v14 = v4;
  if ( v3 > dword_100232C8 - 2 )
    v3 = dword_100232C8 - 2;
  if ( v4 < dword_100296F4 + 1 )
  {
    v14 = dword_100296F4 + 1;
    v4 = dword_100296F4 + 1;
  }
  v5 = v2 + 1;
  if ( v2 + 1 < v3 )
  {
    do
    {
      v6 = sub_1000C390(dword_10035774, v5, v5, 1);
      if ( v6 < *a1 )
      {
        *a1 = v6;
        v2 = v5;
      }
      if ( 2 * v6 > 0x8000 )
        break;
      ++v5;
    }
    while ( v5 < v3 );
    v4 = v14;
  }
  v7 = a2 - 1;
  if ( a2 - 1 >= v4 )
  {
    do
    {
      v8 = sub_1000C390(dword_10035774, v7, v7, 1);
      if ( v8 < *a1 )
      {
        *a1 = v8;
        v2 = v7;
      }
      if ( 2 * v8 > 0x8000 )
        break;
      --v7;
    }
    while ( v7 >= v14 );
  }
  v12 = sub_1000C390(dword_10035774, v2 + 1, v2 + 1, 1);
  v11 = *a1;
  v9 = sub_1000C390(dword_10035774, v2 - 1, v2 - 1, 1);
  return (v2 << 16) + sub_1000C700(v9, v11, v12, a1);
}

// ---- 10009e80 sub_10009E80
int __cdecl sub_10009E80(int a1, int a2)
{
  char frame_[8] __attribute__((aligned(8)));
#define v11 (*(int *)(frame_ + 4))
  int v2; // esi
  int v3; // edi
  int v4; // eax
  int v5; // eax
  int v6; // eax
  int v7; // eax
  int v8; // esi
  int v9; // esi


  v11 = dword_100296FC;
  dword_10029730 -= dword_100296FC >> 12;
  v2 = sub_1000CE00(dword_10029730, &v11);
  v3 = *(int *)(*(int *)a2 + 8);
  if ( v3 != 0 )
    sub_100097D0(dword_100232CC);
  if ( sub_1000A050(v2, v3) != 0 )
  {
    while ( dword_1002970C > v2 )
    {
      v4 = sub_100097D0(dword_10029730);
      v3 = sub_1000D130(v3, v4);
      if ( dword_10029730 < (v11 >> 12) + 16 * dword_100232C8 )
      {
        sub_100097D0(dword_10029730);
        break;
      }
      v5 = sub_1000CDB0(dword_10029730, v2);
      if ( v5 == 0 )
        return -3;
      *(int *)a2 = v5;
      v3 = *(int *)(v5 + 8);
      v6 = sub_1000C6F0(v2);
      nullsub_2(dword_10029730, v11, v11 >> 16, v6);
      dword_10029730 -= v11 >> 12;
      v2 = sub_1000CE00(dword_10029730, &v11);
      if ( sub_1000A050(v2, v3) == 0 )
        break;
    }
  }
  if ( dword_10029730 <= dword_100232CC )
  {
    v7 = sub_100097D0(dword_10029730);
    v8 = sub_1000D130(v3, v7);
    sub_100097D0(dword_100232CC);
    if ( v8 != 0 )
    {
      dword_100232CC = sub_100097E0(*(int *)(v8 + 4));
      v9 = *(int *)(v8 + 8);
      if ( v9 != 0 )
        sub_1000D0F0(*(int *)(v9 + 12));
      else
        sub_1000D0F0(dword_10065CB0);
      sub_100097D0(dword_100232CC);
    }
    else
    {
      dword_100232CC = sub_100097E0(0);
      sub_100097D0(dword_100232CC);
    }
  }
  dword_10035758 = sub_100097D0(dword_100232CC);
  dword_1002F744 = sub_100097D0(dword_10029730);
  return 0;
}
#undef v11


// ---- 1000a050 sub_1000A050
int __cdecl sub_1000A050(int a1, int a2)
{
  int v2; // edx
  BOOL v3; // esi
  int v4; // eax
  int v5; // eax
  int v6; // eax
  bool v7; // cc
  int result; // eax

  HIWORD(v2) = HIWORD(dword_100232CC);
  v3 = dword_10029730 > dword_100232CC;
  if ( dword_10029730 > dword_100232CC || a2 == 0 )
    return v3;
  LOWORD(v2) = *(_WORD *)(a2 + 2);
  v4 = sub_1000C210(v2);
  v5 = sub_1000C260(v4);
  v6 = sub_1000C6E0(v5);
  if ( v6 < 0x2000 )
    v6 = (int)((unsigned)v6 << 7) >> 8;
  v7 = v6 <= a1;
  result = 1;
  if ( v7 )
    return v3;
  return result;
}

// ---- 1000a0b0 sub_1000A0B0
double __cdecl sub_1000A0B0(double a1)
{
  double v1; // st7

  v1 = a1 * 0x1.1111111111111p-2 * (a1 * 0x1.1111111111111p-2);
  return v1 * (((((v1 * 0.0045813 + 0.0360768) * v1 + 0.2659732) * v1 + 1.2067492) * v1 + 3.0899424) * v1 + 3.5156229)
       + 1.0;
}

// ---- 1000a100 sub_1000A100
int __cdecl sub_1000A100(double a1)
{
  char frame_[400] __attribute__((aligned(8)));
#define v9 (*(int *)(frame_ + 0))
#define v10 (*(double *)(frame_ + 0))
#define v11 (*(int *)(frame_ + 0))
#define v12 (*(double *)(frame_ + 8))
#define v13 (*(double *)(frame_ + 8))
#define v14 (*(double *)(frame_ + 16))
#define v15 (*(double *)(frame_ + 16))
#define v16 (*(double *)(frame_ + 24))
#define v17 (*(double *)(frame_ + 32))
#define v18 (*(char *)(frame_ + 40))
  int v1; // esi
  double *v2; // edi
  double v3; // st7
  double *v4; // ebx
  int v5; // esi
  int v6; // edi
  double v7; // st7
  int result; // eax











  v12 = (a1 + 307.95) * 0.00002267573696145125;
  v17 = 1.0 - (v12 + v12);
  v1 = 1;
  v9 = 1;
  v2 = (double *)&v18;
  v14 = 1.0 / sub_1000A0B0(1.50641);
  do
  {
    v16 = (double)v9;
    v10 = sub_1000A0B0(sqrt((double)(2025 - v1 * v1) * 0.0004938271604938272) * 1.50641) * v14;
    v3 = sub_1000A270(v16 * v12) * v10;
    ++v1;
    ++v2;
    v3 = v3 / (v16 * 3.14159265);
    v9 = v1;
    *(v2 - 1) = -v3;
  }
  while ( v1 < 46 );
  v11 = 0;
  v4 = &dbl_100294E0;
  do
  {
    v13 = 0.0;
    v5 = -18;
    v6 = v11 + 18;
    do
    {
      v15 = sub_1000A250(&v17, 46, v6);
      v7 = sub_1000A250(dword_100232C0, 19, v5++);
      --v6;
      v13 = v7 * v15 + v13;
    }
    while ( v5 < 19 );
    result = HIDWORD(v13);
    *v4++ = v13;
    ++v11;
  }
  while ( (int)v4 < (int)&dword_100296E0 );
  return result;
}
#undef v9
#undef v10
#undef v11
#undef v12
#undef v13
#undef v14
#undef v15
#undef v16
#undef v17
#undef v18


// ---- 1000a250 sub_1000A250
double __cdecl sub_1000A250(int a1, int a2, int a3)
{
  int v3; // eax

  v3 = a3;
  if ( a3 < 0 )
    v3 = -a3;
  if ( v3 >= a2 )
    return 0.0;
  else
    return *(double *)(a1 + 8 * v3);
}

// ---- 1000a270 sub_1000A270
double __cdecl sub_1000A270(double a1)
{
  double v1; // st7
  double v2; // st6

  v1 = 1.0;
  if ( a1 < 0.0 )
  {
    a1 = a1 * -1.0;
    v1 = -1.0;
  }
  v2 = a1 - (double)(int)(__int64)a1;
  if ( v2 > 0.5 )
  {
    v2 = 1.0 - v2;
    v1 = v1 * -1.0;
  }
  if ( v2 > 0.25 )
    v2 = 0.5 - v2;
  return v1 * ((6.281732324094532 - (41.13183249049235 - v2 * v2 * 74.14366385494753) * (v2 * v2)) * v2);
}

// ---- 1000a310 sub_1000A310
double __cdecl sub_1000A310(int a1)
{
  if ( a1 < 0 || a1 >= dword_10029700 )
    return (double)0;
  else
    return (double)*(__int16 *)(dword_10035768 + 2 * a1);
}

// ---- 1000a350 sub_1000A350
double __cdecl sub_1000A350(int a1)
{
  if ( a1 < 0 || a1 >= dword_10029700 )
    return 0.0;
  else
    return ((double)*(__int16 *)(dword_10035768 + 4 * a1 + 2) + (double)*(__int16 *)(dword_10035768 + 4 * a1)) * 0.5;
}

// ---- 1000a410 sub_1000A410
int __cdecl sub_1000A410(__int16 *a1)
{
  return *a1;
}

// ---- 1000a420 sub_1000A420
int __cdecl sub_1000A420(__int16 *a1)
{
  return (*a1 + a1[1]) >> 1;
}

// ---- 1000a430 sub_1000A430
double __cdecl sub_1000A430(__int16 *a1)
{
  int v1; // edx
  __int16 *v2; // esi
  __int16 *v3; // eax
  double *v4; // ecx
  double result; // st7
  double v6; // st6
  int v7; // [esp+8h] [ebp+4h]

  v1 = 2 * dword_1002971C;
  v2 = &a1[dword_1002971C];
  v3 = &a1[-dword_1002971C];
  v4 = (double *)&unk_100294E8;
  result = (double)*a1 * dbl_100294E0;
  do
  {
    ++v4;
    v6 = (double)*v2;
    v7 = *v3;
    v3 = (__int16 *)((char *)v3 - v1);
    v2 = (__int16 *)((char *)v2 + v1);
    result = result + (v6 + (double)v7) * *(v4 - 1);
  }
  while ( (int)v4 < (int)&dword_100296E0 );
  return result;
}

// ---- 1000a490 sub_1000A490
double __cdecl sub_1000A490(__int16 *a1)
{
  char frame_[8] __attribute__((aligned(8)));
#define v2 (*(double *)(frame_ + 0))


  v2 = sub_1000A430(a1 + 1);
  return (sub_1000A430(a1) + v2) * 0.5;
}
#undef v2


// ---- 1000a4c0 sub_1000A4C0
void __cdecl sub_1000A4C0(int a1, int a2, int a3)
{
  int v3; // esi
  int v4; // edi
  int v5; // ebp
  _WORD *v6; // ebx
  double *v7; // ebp
  _WORD *v8; // ebx
  double *v9; // [esp+14h] [ebp+4h]

  v3 = a1;
  v4 = a1 & 3;
  v5 = a1 >> 2;
  if ( (a1 & 3) == 0 )
    v4 = 4;
  if ( a1 < a2 )
  {
    v6 = (_WORD *)((char *)&unk_100232D8 + 2 * a1);
    v9 = (double *)((char *)&unk_10029738 + 8 * v5);
    do
    {
      *v6 = ((int (*)())(uintptr_t)(unsigned)dword_10029708)(dword_100296F8);
      if ( v4 >= 4 )
      {
        ++v5;
        *v9 = sub_1000A5B0(v3 + dword_100296E0);
        v4 = 0;
        ++v9;
      }
      ++v4;
      ++v3;
      ++v6;
      dword_100296F8 += 2 * dword_1002971C;
    }
    while ( v3 < a2 );
  }
  if ( a3 == 1 && v3 < 12288 )
  {
    v7 = (double *)((char *)&unk_10029738 + 8 * v5);
    v8 = (_WORD *)((char *)&unk_100232D8 + 2 * v3);
    do
    {
      *v8 = 0;
      if ( v4 >= 4 )
      {
        *v7++ = sub_1000A5B0(v3 + dword_100296E0);
        v4 = 0;
      }
      ++v8;
      ++v3;
      dword_100296F8 += 2;
    }
    while ( (int)v8 < (int)&dword_100292D8 );
  }
}

// ---- 1000a5b0 sub_1000A5B0
double __cdecl sub_1000A5B0(int a1)
{
  char frame_[16] __attribute__((aligned(8)));
#define v6 (*(double *)(frame_ + 0))
#define v7 (*(double *)(frame_ + 8))
  int v1; // ebx
  int v2; // edi
  double *v3; // esi
  double v4; // st7



  v1 = 1;
  v2 = a1 - 1;
  v3 = (double *)&unk_100294E8;
  v6 = ((double (*)())(uintptr_t)(unsigned)dword_100232C4)(a1) * dbl_100294E0;
  do
  {
    v7 = ((double (*)())(uintptr_t)(unsigned)dword_100232C4)(v1 + a1);
    v4 = ((double (*)())(uintptr_t)(unsigned)dword_100232C4)(v2--);
    ++v3;
    ++v1;
    v6 = (v4 + v7) * *(v3 - 1) + v6;
  }
  while ( (int)v3 < (int)&dword_100296E0 );
  return v6;
}
#undef v6
#undef v7


// ---- 1000a620 sub_1000A620
int __cdecl sub_1000A620(int a1, char *a2, int a3)
{
  char frame_[376] __attribute__((aligned(8)));
#define v55 (*(int *)(frame_ + 4))
#define v56 (*(int *)(frame_ + 4))
#define v57 (*(int *)(frame_ + 4))
#define i (*(int *)(frame_ + 8))
#define j (*(int *)(frame_ + 8))
#define v60 (*(int *)(frame_ + 12))
#define v62 ((_BYTE *)(frame_ + 16))
#define v63 ((_BYTE *)(frame_ + 24))
#define v64 (*(int *)(frame_ + 32))
#define v65 (*(int *)(frame_ + 36))
#define v66 ((_DWORD *)(frame_ + 40))
#define v67 (*(int *)(frame_ + 60))
#define v68 (*(_QWORD *)(frame_ + 64))
#define v69 (*(_QWORD *)(frame_ + 72))
#define v70 ((_BYTE *)(frame_ + 80))
#define v71 (*(int *)(frame_ + 120))
#define v72 ((_DWORD *)(frame_ + 248))
  int v3; // ecx
  int v4; // edi
  int v5; // ebx
  int *v6; // ebp
  int v7; // edx
  int v8; // eax
  int v9; // eax
  int v10; // esi
  int v11; // edx
  int *v12; // edi
  int v13; // eax
  int v14; // eax
  bool v15; // cc
  int v16; // ebp
  int v17; // ebx
  signed int v18; // esi
  int v19; // edi
  int v20; // eax
  int v21; // eax
  int v22; // edi
  int v23; // eax
  int v24; // eax
  int v25; // ebp
  _DWORD *v26; // esi
  _QWORD *v27; // edi
  int v28; // ebx
  int v29; // eax
  _DWORD *v30; // ecx
  char *v31; // ebp
  _DWORD *v32; // ebx
  char *v33; // esi
  char *v34; // edi
  int v35; // ecx
  int v36; // edx
  int v38; // eax
  int v39; // ecx
  int v40; // eax
  int v41; // esi
  int v42; // edi
  int v43; // ebx
  int v44; // ebp
  int v45; // edi
  int v46; // ebp
  int v47; // ebx
  int v48; // esi
  int v49; // eax
  int v50; // eax
  int v51; // eax
  __int16 v52; // ax
  int v53; // [esp-Ch] [ebp-90h]
  int v54; // [esp-8h] [ebp-8Ch]






  _BYTE *v61; // [esp+18h] [ebp-6Ch]











  int v73; // [esp+190h] [ebp+10Ch]

  v3 = a1;
  v4 = *(_DWORD *)(a1 + 4);
  v5 = 0;
  v6 = &v71;
  v7 = v4 >> 4;
  v8 = *((int *)a2 + 1) >> 4;
  v64 = 0;
  v65 = 0;
  memset(v66, 0, (sizeof(_DWORD) * 5));
  if ( v8 <= (v4 >> 4) + dword_10065C90 || (char *)a1 == a2 || ((char *)(uintptr_t)*(unsigned *)(a1 + 12)) == a2 )
    return 0;
  v9 = (v8 - v7) >> 5;
  v60 = v9;
  v10 = v7 + (v9 >> 1);
  v11 = 16 * v7;
  if ( v4 < v11 )
  {
    do
    {
      if ( (char *)v3 == a2 )
        break;
      v3 = *(_DWORD *)(v3 + 12);
    }
    while ( *(_DWORD *)(v3 + 4) < v11 );
  }
  v12 = v72;
  for ( i = 32; i != 0; --i )
  {
    if ( *(_DWORD *)(v3 + 4) < 16 * v10 )
    {
      do
      {
        if ( (char *)v3 == a2 )
          break;
        v3 = *(_DWORD *)(v3 + 12);
      }
      while ( *(_DWORD *)(v3 + 4) < 16 * v10 );
      v9 = v60;
    }
    if ( v3 == a1 )
      *v6 = v3;
    else
      *v6 = *(_DWORD *)(v3 + 8);
    if ( v5 < *(_WORD *)(v3 + 2) )
      v5 = *(_WORD *)(v3 + 2);
    *v12 = v10;
    v10 += v9;
    ++v6;
    ++v12;
  }
  v13 = sub_1000C260(dword_10065C9C + ((3 * (v5 - dword_10065C9C)) >> 2));
  v67 = sub_1000C6E0(v13);
  v14 = a3 + 1;
  v15 = a3 + 1 <= 6;
  v73 = a3 + 1;
  v55 = 6;
  if ( v15 )
    v55 = v14;
  for ( j = 0; j < 32; ++j )
  {
    v16 = (&v71)[j];
    v17 = *(_DWORD *)(*(_DWORD *)(v16 + 12) + 4) - *(_DWORD *)(v16 + 4);
    v18 = (((v17 >> 4) - 1) & 0xFFFFFFFC) + 4;
    sub_1000AF10(v72[j], ((((2 * v17) >> 4) - 1) & 0xFFFFFFFC) + 4);
    sub_1000C340(&unk_10032758, v18 >> 2, v62);
    sub_1000AEE0(&unk_10032758, ((((2 * v17) >> 4) - 1) & 0xFFFFFFFC) + 4, v18, &v68, v62);
    v19 = 2;
    if ( v55 >= 2 )
    {
      v61 = v70;
      while ( 1 )
      {
        v20 = ((int)sub_1000D3B0(v17, v19) >> 4) + 2;
        LOBYTE(v20) = v20 & 0xFC;
        if ( v20 < dword_100296F4 )
          break;
        sub_1000AEE0(&unk_10032758, v20, v18, v61, v62);
        ++v19;
        v61 += 8;
        if ( v19 > v55 )
          goto LABEL_27;
      }
      v55 = v19 - 1;
    }
LABEL_27:
    v21 = sub_1000C260(*(_WORD *)(*(_DWORD *)(v16 + 12) + 2));
    v22 = sub_1000C6E0(v21);
    v23 = sub_1000C260(*(_WORD *)(v16 + 2));
    v24 = sub_1000C6E0(v23);
    if ( v67 <= v22 && v67 <= v24 )
    {
      v25 = v55;
    }
    else
    {
      ++v65;
      sub_1000AEE0(&unk_10032758, v18, v18, &v69, v62);
      if ( v68 < v69 && 2 * v18 < dword_100232C8 )
      {
        sub_1000D210(v63, &v69, &v68);
        if ( sub_1000D250(v63, v62, 0x8000) > dword_10065C80 )
          ++v64;
      }
      v25 = v55;
      if ( v55 >= 2 )
      {
        v26 = v66;
        v27 = (_QWORD *)v70;
        v28 = v55 - 1;
        do
        {
          if ( *v27 <= v69 || (sub_1000D210(v63, v27, &v69), 2 * sub_1000D250(v63, v62, 0x8000) < dword_10065C80) )
            ++*v26;
          ++v27;
          ++v26;
          --v28;
        }
        while ( v28 != 0 );
      }
    }
  }
  v29 = 2;
  v56 = 1;
  if ( v25 >= 2 )
  {
    v30 = v66;
    do
    {
      if ( 32 * *v30 >= 9 * v65 )
        v56 = v29;
      ++v29;
      ++v30;
    }
    while ( v29 <= v25 );
    if ( v56 > 1 )
    {
      v31 = a2;
      v32 = (_DWORD *)a1;
      v33 = a2;
      v34 = ((char *)(uintptr_t)((unsigned *)(a2))[2]);
      do
      {
        if ( sub_1000AFC0(
               *((_DWORD *)v34 + 1),
               *((_DWORD *)v33 + 1),
               v56,
               (*((_WORD *)v33 + 1) + (unsigned int)*((_WORD *)v34 + 1)) >> 1,
               *v33,
               v34) == 0 )
          return -1;
        v33 = v34;
        v34 = ((char *)(uintptr_t)((unsigned *)(v34))[2]);
      }
      while ( v33 != (char *)a1 );
      LOWORD(v35) = *(_WORD *)(a1 + 2);
      if ( sub_1000AFC0(dword_1002F744, *(_DWORD *)(a1 + 4), v56, v35, *v33, *(_DWORD *)(a1 + 8)) == 0 )
        return -1;
      LOWORD(v36) = *((_WORD *)a2 + 1);
      v54 = *v33;
      v53 = v36;
      v38 = sub_100097D0(dword_100232CC);
      if ( sub_1000AFC0(*((_DWORD *)a2 + 1), v38, v56, v53, v54, a2) == 0 )
        return -1;
      v39 = v56 - 1;
      do
      {
        if ( v32[2] != 0 )
          v32 = (_DWORD *)v32[2];
        if ( *((_DWORD *)v31 + 3) != 0 )
          v31 = ((char *)(uintptr_t)((unsigned *)(v31))[3]);
        --v39;
      }
      while ( v39 != 0 );
      if ( v73 > 6 )
      {
        v40 = sub_1000D3B0(v73, v56);
        sub_1000A620(v32, v31, v40);
      }
      return (*(_DWORD *)(v32[3] + 4) - v32[1]) << 12;
    }
  }
  if ( v64 < 9 )
    return (*(_DWORD *)(*(_DWORD *)(a1 + 12) + 4) - *(_DWORD *)(a1 + 4)) << 12;
  v41 = *(_DWORD *)(a1 + 12);
  v42 = *(_DWORD *)(v41 + 4) - *(_DWORD *)(a1 + 4);
  if ( (char *)v41 == a2 )
    goto LABEL_70;
  while ( 1 )
  {
    v43 = *(_DWORD *)(v41 + 12);
    sub_1000D0F0(v41);
    if ( (char *)v43 == a2 )
      break;
    v41 = *(_DWORD *)(v43 + 12);
    v42 = *(_DWORD *)(v41 + 4) - *(_DWORD *)(v43 + 4);
    if ( (char *)v41 == a2 )
      goto LABEL_70;
  }
  dword_100232CC = sub_100097E0(2 * *((_DWORD *)a2 + 1) - *(_DWORD *)(*((_DWORD *)a2 + 2) + 4));
  if ( (char *)v41 == a2 )
  {
LABEL_70:
    sub_1000D0F0(v41);
    v57 = v42 << 12;
  }
  else
  {
    v57 = (*(_DWORD *)(*(_DWORD *)(a1 + 12) + 4) - *(_DWORD *)(a1 + 4)) << 12;
  }
  if ( a1 == dword_1002F73C )
    return v57;
  v44 = *(_DWORD *)(a1 + 4);
  v45 = *(_DWORD *)(*(_DWORD *)(a1 + 12) + 4) - v44;
  v46 = v44 - v45;
  v47 = v46 >> 4;
  v48 = v45 >> 4;
  if ( dword_10035758 >= v46 )
    goto LABEL_82;
  while ( v47 > 3 * v48 + 4 )
  {
    v49 = 2 * v48 - 1;
    LOBYTE(v49) = v49 & 0xFC;
    sub_1000AF10(v47, v49 + 4);
    v57 = sub_1000AD00(&unk_10032758, v48, v62, v63);
    v50 = sub_1000D250(v62, v63, 0x8000);
    if ( v50 >= dword_1002970C )
      break;
    v51 = sub_1000C6F0(v50);
    v52 = sub_1000C220(v51);
    a1 = sub_1000CC60(v46, v52, 7);
    if ( a1 == 0 )
      return -3;
    v45 = v57 >> 12;
    v46 -= v57 >> 12;
    v48 = v57 >> 16;
    v47 = v46 >> 4;
    if ( dword_10035758 >= v46 )
      goto LABEL_82;
  }
  if ( dword_10035758 >= v46 || v47 <= 3 * v48 + 4 )
  {
LABEL_82:
    v46 += v45;
    a1 = *(_DWORD *)(a1 + 12);
    sub_1000D0F0(*(_DWORD *)(a1 + 8));
  }
  if ( a1 != dword_1002F73C )
    v57 = (*(_DWORD *)(*(_DWORD *)(a1 + 12) + 4) - *(_DWORD *)(a1 + 4)) << 12;
  dword_1002F744 = v46;
  dword_10029730 = sub_100097E0(v46);
  return v57;
}
#undef v55
#undef v56
#undef v57
#undef i
#undef j
#undef v60
#undef v62
#undef v63
#undef v64
#undef v65
#undef v66
#undef v67
#undef v68
#undef v69
#undef v70
#undef v71
#undef v72


// ---- 1000ad00 sub_1000AD00
int __cdecl sub_1000AD00(int a1, int a2, int a3, int a4)
{
  sub_1000C340(a1, (a2 + 2) >> 2, a4);
  return sub_1000AD40(a1, a2, a2, a3, a4, 0);
}

// ---- 1000ad40 sub_1000AD40
int __cdecl sub_1000AD40(int a1, int a2, int a3, _DWORD *a4, int a5, int a6)
{
  char frame_[24] __attribute__((aligned(8)));
#define v17 (*(_QWORD *)(frame_ + 0))
#define v18 ((_BYTE *)(frame_ + 8))
#define v19 ((_BYTE *)(frame_ + 16))
  signed int v6; // ebx
  signed int v7; // ebp
  int v8; // eax
  int v9; // ebp
  int i; // edi
  int v11; // edx
  int v12; // edi
  int v13; // eax
  int v14; // edx
  int v15; // edi



  int v20; // [esp+34h] [ebp+Ch]
  int v21; // [esp+40h] [ebp+18h]

  v6 = (a2 + 2) & 0xFFFFFFFC;
  v7 = (a3 + 2) & 0xFFFFFFFC;
  if ( a6 != 0 )
  {
    v20 = (17 * v6) >> 4;
    v8 = 15 * v6;
  }
  else
  {
    v20 = (21 * v6) >> 4;
    v8 = 12 * v6;
  }
  v21 = v8 >> 4;
  v9 = v7 >> 2;
  sub_1000C2C0(a1, v6 >> 2, v9, a4);
  for ( i = v6 + 4; i < v20; i += 4 )
  {
    sub_1000C2C0(a1, i >> 2, v9, &v17);
    v11 = v17;
    if ( v17 < *(_QWORD *)a4 )
    {
      a4[1] = HIDWORD(v17);
      *a4 = v11;
      a2 = i;
    }
    else if ( (unsigned int)(2 * HIDWORD(v17)) > *(_DWORD *)(a5 + 4) )
    {
      break;
    }
  }
  v12 = v6 - 4;
  if ( v6 - 4 < v21 )
  {
LABEL_17:
    v13 = dword_100296F4;
  }
  else
  {
    while ( 1 )
    {
      v13 = dword_100296F4;
      if ( v12 < dword_100296F4 )
        break;
      sub_1000C2C0(a1, v12 >> 2, v9, &v17);
      v14 = v17;
      if ( v17 < *(_QWORD *)a4 )
      {
        a4[1] = HIDWORD(v17);
        *a4 = v14;
        a2 = v12;
      }
      else if ( (unsigned int)(2 * HIDWORD(v17)) > *(_DWORD *)(a5 + 4) )
      {
        goto LABEL_17;
      }
      v12 -= 4;
      if ( v12 < v21 )
        goto LABEL_17;
    }
  }
  v15 = a2;
  if ( a2 < v13 )
    v15 = v13;
  sub_1000C2C0(a1, (v15 - 4) >> 2, v9, v19);
  sub_1000C2C0(a1, (v15 + 4) >> 2, v9, v18);
  return 4 * ((v15 << 14) + sub_1000C780(v19, a4, v18));
}
#undef v17
#undef v18
#undef v19


// ---- 1000aee0 sub_1000AEE0
int __cdecl sub_1000AEE0(int a1, int a2, int a3, int *a4, int a5)
{
  return sub_1000AD40(a1, a2, a3, a4, a5, 1);
}

// ---- 1000af10 sub_1000AF10
void __cdecl sub_1000AF10(int a1, int a2)
{
  signed int v2; // edi
  int v3; // eax
  double *v4; // esi
  int v5; // eax
  int v6; // edi
  int j; // ebx
  int v8; // ebp
  int i; // [esp+18h] [ebp+8h]

  v2 = ((9 * a2) >> 3) & 0xFFFFFFFC;
  v3 = v2 >> 2;
  v4 = (double *)((char *)&unk_10032758 - 8 * (v2 >> 2));
  if ( v2 + 63 > a1 || a1 + v2 + 63 >= dword_10029700 )
  {
    v8 = 0;
    for ( i = 2 * v3; v8 < i; ++v8 )
      *v4++ = sub_1000A5B0(a1 + v8 - v2);
  }
  else
  {
    v5 = 2 * v3;
    v6 = dword_10035768 + 2 * dword_1002971C * (a1 - v2);
    if ( v5 > 0 )
    {
      for ( j = v5; j != 0; --j )
      {
        *v4++ = ((double (*)())(uintptr_t)(unsigned)dword_10029718)(v6);
        v6 += 8 * dword_1002971C;
      }
    }
  }
}

// ---- 1000afc0 sub_1000AFC0
int __cdecl sub_1000AFC0(int a1, int a2, int a3, int a4, char a5, int a6)
{
  int v6; // eax
  int v7; // eax
  int v8; // ebx
  int v9; // esi
  int v10; // edi
  __int16 v11; // ax

  v6 = a2 - a1;
  if ( a3 == 2 )
  {
    v7 = v6 >> 1;
  }
  else
  {
    if ( a3 == 4 )
    {
      v8 = (v6 + 2) >> 2;
      goto LABEL_7;
    }
    v7 = sub_1000D3B0(v6 + (a3 >> 1), a3);
  }
  v8 = v7;
LABEL_7:
  v9 = a1 + v8 * (a3 - 1);
  v10 = a3 - 1;
  if ( a3 - 1 <= 0 )
    return 1;
  while ( 1 )
  {
    if ( v9 >= 0 && v9 < 16 * dword_10029700 )
    {
      v11 = sub_1000C210(a4);
      if ( sub_1000D160(v9, v11, a5, a6) == 0 )
        break;
    }
    v9 -= v8;
    if ( --v10 <= 0 )
      return 1;
  }
  return 0;
}

// ---- 1000b060 sub_1000B060
int __cdecl sub_1000B060(int a1)
{
  int v1; // esi
  int v2; // ecx
  int v3; // eax
  int v4; // ebx
  int v5; // ebp
  int v6; // eax
  int v7; // esi
  int v8; // edi
  int i; // eax
  int v10; // eax
  int v11; // esi
  int v12; // ebx
  int v13; // eax
  int v14; // edi
  int v15; // edx

  if ( a1 == 0 )
    return 0;
  if ( *(_BYTE *)a1 != 7 )
    return 0;
  v1 = *(int *)(a1 + 12);
  if ( v1 == 0 )
    return 0;
  if ( *(_BYTE *)v1 != 7 )
    return 0;
  v2 = *(int *)(v1 + 4) - dword_1002F744;
  v3 = dword_10035758 - *(int *)(a1 + 4);
  if ( 3 * v3 <= 2 * v2 )
    return 0;
  if ( 3 * v2 <= 2 * v3 )
    return 0;
  v4 = (v2 + v3) >> 1;
  if ( dword_1002F744 - dword_10035758 > 4 * v4 || v4 + dword_1002F744 >= *(int *)(dword_1002F73C + 4) )
    return 0;
  v5 = sub_1000CC60(dword_10035758, *(_WORD *)(a1 + 2), 7);
  v6 = sub_1000CC60(dword_1002F744, *(_WORD *)(v1 + 2), 7);
  v7 = v6;
  if ( v5 == 0 || v6 == 0 )
    return -3;
  v8 = v4 + *(int *)(v5 + 4);
  if ( *(int *)(v6 + 4) > v8 )
  {
    while ( sub_1000CC60(v8, *(_WORD *)(v5 + 2), 7) != 0 )
    {
      v8 += v4;
      if ( *(int *)(v7 + 4) <= v8 )
        goto LABEL_14;
    }
    return -3;
  }
LABEL_14:
  for ( i = *(int *)(v7 + 12); *(int *)(i + 4) <= v8; i = *(int *)(v7 + 12) )
  {
    v7 = i;
    sub_1000D0F0(*(int *)(i + 8));
  }
  v10 = sub_1000D3B0((v8 - *(int *)(v7 + 4)) << 15, *(int *)(*(int *)(v7 + 12) + 4) - *(int *)(v7 + 4));
  *(int *)(v7 + 4) = v8;
  v11 = *(int *)(v7 + 12);
  v12 = v10;
  if ( *(int *)(v11 + 12) != 0 )
  {
    do
    {
      v13 = *(int *)(v11 + 12);
      *(int *)(v11 + 4) += (v12 * (*(int *)(v13 + 4) - *(int *)(v11 + 4))) >> 15;
      v11 = v13;
    }
    while ( *(int *)(v13 + 12) != 0 );
  }
  v14 = sub_100097D0(dword_100232CC) - *(int *)(v11 + 4);
  v15 = ((v14 * v12) >> 15) + *(int *)(v11 + 4);
  *(int *)(v11 + 4) = v15;
  if ( sub_100097E0(v15) < 32 * dword_100232C8 )
  {
    dword_100232CC = sub_100097E0(v14 + *(int *)(v11 + 4));
  }
  else
  {
    dword_100232CC = sub_100097E0(*(int *)(v11 + 4));
    sub_1000D0F0(v11);
  }
  return 1;
}

// ---- 1000b250 sub_1000B250
void sub_1000B250()
{
  char frame_[8] __attribute__((aligned(8)));
#define v9 (*(int *)(frame_ + 0))
#define v10 (*(int *)(frame_ + 4))
  char v0; // cl
  int v1; // esi
  int v2; // ebp
  int v3; // ecx
  int v4; // edi
  int v5; // ebx
  int v6; // ebp
  int v7; // ebx
  int i; // edi



  v0 = dword_100232B4;
  v1 = dword_10065CB0;
  if ( dword_100232B4 != 0 )
  {
    if ( dword_100232B4 <= 0 )
    {
      if ( dword_100232B4 < -10 )
      {
        v0 = -10;
        dword_100232B4 = -10;
      }
      v7 = 1 << -v0;
      if ( dword_10065CB0 != 0 )
      {
        do
        {
          if ( *(_BYTE *)v1 == 7 )
          {
            for ( i = 1; i < v7; ++i )
            {
              if ( *(int *)(v1 + 12) == 0 )
                break;
              sub_1000D0F0(*(int *)(v1 + 12));
            }
          }
          v1 = *(int *)(v1 + 12);
        }
        while ( v1 != 0 );
      }
    }
    else
    {
      if ( dword_100232B4 > 10 )
      {
        v0 = 10;
        dword_100232B4 = 10;
      }
      v2 = 1 << v0;
      v9 = 1 << v0;
      if ( *(int *)(dword_10065CB0 + 12) != 0 )
      {
        do
        {
          v3 = *(int *)(v1 + 12);
          v10 = v3;
          if ( *(_BYTE *)v1 == 7 && *(_BYTE *)v3 == 7 )
          {
            v4 = *(int *)(v1 + 4);
            v5 = (*(int *)(v3 + 4) - v4) / v2;
            if ( v5 > 1 && v2 > 1 )
            {
              v6 = v2 - 1;
              do
              {
                v4 += v5;
                --v6;
                v1 = sub_1000D160(v4, *(_WORD *)(v1 + 2), 7, v1);
              }
              while ( v6 != 0 );
              v2 = v9;
              v3 = v10;
            }
          }
          v1 = v3;
        }
        while ( *(int *)(v3 + 12) != 0 );
      }
    }
  }
}
#undef v9
#undef v10


// ---- 1000b350 sub_1000B350
int __cdecl sub_1000B350(int a1)
{
  char frame_[24] __attribute__((aligned(8)));
#define i (*(int *)(frame_ + 4))
#define v8 (*(double *)(frame_ + 16))
  int v1; // edi
  int v2; // eax
  int v3; // ecx
  int v5; // esi
  int v6; // ebx



  v1 = 0;
  v2 = *(int *)(a1 + 12);
  if ( v2 == 0 )
    return 0;
  do
  {
    v3 = v2;
    ++v1;
    v2 = *(int *)(v2 + 12);
  }
  while ( v2 != 0 );
  if ( v1 == 0 )
    return 0;
  v8 = sub_1000B430(a1, v3);
  v5 = *(int *)(a1 + 12);
  v6 = 1;
  for ( i = 1; v6 <= v1; i = v6 )
  {
    ++v6;
    *(int *)(v5 + 4) += sub_1000B3F0((double)i * v8 / (double)v1);
    v5 = *(int *)(v5 + 12);
  }
  return 1;
}
#undef i
#undef v8


// ---- 1000b3f0 sub_1000B3F0
int __cdecl sub_1000B3F0(double a1)
{
  _BYTE v2; // c0
  _BYTE v3; // c3
  __int64 v4; // rax

  if ( a1 <= 0.0 )
    LODWORD(v4) = -(int)(__int64)(-a1 * 16.0 + 0.5);
  else
    return (__int64)(a1 * 16.0 + 0.5);
  return v4;
}

// ---- 1000b430 sub_1000B430
double __cdecl sub_1000B430(int a1, int *a2)
{
  char frame_[40] __attribute__((aligned(8)));
#define v37 (*(int *)(frame_ + 4))
#define i (*(int *)(frame_ + 4))
#define v39 (*(int *)(frame_ + 4))
#define v40 (*(int *)(frame_ + 4))
#define v41 (*(int *)(frame_ + 4))
#define v42 (*(int *)(frame_ + 4))
#define v43 (*(int *)(frame_ + 4))
#define v44 (*(double *)(frame_ + 8))
#define v45 (*(double *)(frame_ + 16))
#define v46 (*(double *)(frame_ + 24))
#define v47 (*(double *)(frame_ + 32))
  int v2; // edx
  int v3; // eax
  int v4; // edi
  int v5; // edi
  int v6; // ecx
  double *v7; // ebx
  int v8; // edx
  int v9; // ecx
  int v10; // esi
  int v11; // edx
  int v12; // ebx
  double v13; // st7
  int v14; // ecx
  double *v15; // edx
  double v16; // st6
  int v17; // edx
  double v18; // st4
  double *v19; // ecx
  double v20; // st6
  double v21; // st6
  double v22; // st6
  int v23; // ecx
  char v24; // fps^1
  double v25; // st7
  char v26; // ah
  bool v27; // c0
  bool v28; // c3
  int v29; // edx
  double v30; // st7
  double v31; // st7
  double v32; // st7
  int v33; // edx
  double v34; // st7
  double v35; // st7












  v2 = a2[2];
  v3 = a2[1];
  if ( v2 != 0 )
    v4 = v3 - *(int *)(v2 + 4);
  else
    v4 = *(int *)(a2[3] + 4) - v3;
  v5 = v4 >> 4;
  v6 = *(int *)(a1 + 4);
  v7 = (double *)((char *)&unk_1004DC80 + 8 * v5);
  v8 = v6 >> 4;
  dword_10065C98 = (int)v7;
  v37 = v6 - 16 * (v6 >> 4);
  v9 = v3 >> 4;
  v47 = (double)v37 * 0.0625;
  v10 = -v5;
  dword_10065CA0 = (int)&unk_10035C60 + 8 * v5;
  v46 = (double)(v3 - 16 * (v3 >> 4)) * 0.0625;
  if ( -v5 < v5 )
  {
    v11 = v8 - v9;
    v12 = v9 - v5;
    for ( i = v11; ; v11 = i )
    {
      *(double *)(dword_10065C98 + 8 * v10) = sub_1000A5B0(v12 + v11);
      *(double *)(dword_10065CA0 + 8 * v10++) = sub_1000A5B0(v12++);
      if ( v10 >= v5 )
        break;
    }
    v7 = (double *)dword_10065C98;
  }
  v39 = 1;
  if ( *v7 <= 0.0 )
    v39 = -1;
  v13 = (double)v39;
  v14 = 0;
  v40 = 0;
  if ( v13 * *v7 > 0.0 )
  {
    v15 = v7;
    do
    {
      ++v15;
      ++v14;
    }
    while ( v13 * *v15 > 0.0 );
    v40 = v14;
  }
  v16 = v7[v14 - 1];
  v17 = 0;
  v18 = (double)v40;
  v41 = 0;
  v44 = v16 / (v16 - v7[v14]) + v18 - 1.0;
  if ( v13 * *v7 > 0.0 )
  {
    v19 = v7;
    do
    {
      --v19;
      --v17;
    }
    while ( v13 * *v19 > 0.0 );
    v41 = v17;
  }
  v20 = v7[v17 + 1];
  v21 = (double)v41 + 1.0 - v20 / (v20 - v7[v17]);
  if ( v21 + v44 <= 0.0 )
  {
    v45 = v44;
    v13 = v13 * -1.0;
  }
  else
    v45 = v21;
  v42 = 1;
  if ( *(double *)dword_10065CA0 <= 0.0 )
    v42 = -1;
  v22 = (double)v42;
  v23 = 0;
  v43 = 0;
  v25 = v22 * *(double *)dword_10065CA0;
  v26 = v24;
  v27 = v25 < 0.0;
  v28 = v25 == 0.0;
  if ( v22 * v13 < 0.0 )
  {
    if ( !v27 && !v28 )
    {
      v29 = dword_10065CA0;
      do
      {
        v30 = v22 * *(double *)(v29 + 8);
        v29 += 8;
        ++v23;
      }
      while ( v30 > 0.0 );
      v43 = v23;
    }
    v31 = *(double *)(dword_10065CA0 + 8 * v23 - 8);
    v32 = v31 / (v31 - *(double *)(dword_10065CA0 + 8 * v23)) + (double)v43 - 1.0;
  }
  else
  {
    if ( !v27 && !v28 )
    {
      v33 = dword_10065CA0;
      do
      {
        v34 = v22 * *(double *)(v33 - 8);
        v33 -= 8;
        --v23;
      }
      while ( v34 > 0.0 );
      v43 = v23;
    }
    v35 = *(double *)(dword_10065CA0 + 8 * v23 + 8);
    v32 = (double)v43 + 1.0 - v35 / (v35 - *(double *)(dword_10065CA0 + 8 * v23));
  }
  return v32 - v46 - (v45 - v47);
}
#undef v37
#undef i
#undef v39
#undef v40
#undef v41
#undef v42
#undef v43
#undef v44
#undef v45
#undef v46
#undef v47


// ---- 1000b6d0 sub_1000B6D0
int sub_1000B6D0()
{
  char frame_[8] __attribute__((aligned(8)));
#define v5 (*(double *)(frame_ + 0))
  int result; // eax
  int v1; // esi
  int v2; // eax
  int *i; // esi
  int v4; // ecx


  result = dword_10029734;
  if ( dword_10029734 < dword_100296EC && dword_10029734 > 0 )
  {
    v1 = sub_1000B770(dword_100296EC);
    v2 = sub_1000B770(dword_10029734);
    result = sub_1000B7A0(v2, v1, &v5);
    if ( result != 0 )
    {
      for ( i = ((int *)(uintptr_t)*(unsigned *)(v1 + 12)); i != nullptr; i = (int *)i[3] )
      {
        v4 = sub_1000B3F0(v5) + i[1];
        i[1] = v4;
        result = v4;
        if ( v4 >= 16 * dword_10029700 )
        {
          i = (int *)i[2];
          result = sub_1000D0F0(i[3]);
        }
      }
    }
  }
  return result;
}
#undef v5


// ---- 1000bb00 sub_1000BB00
void sub_1000BB00()
{
  int v0; // esi
  int v1; // ebx
  int v2; // eax
  int v3; // ecx
  int v4; // edx
  int v5; // edi
  int v6; // kr04_4

  v0 = dword_10029720;
  if ( dword_10029720 > 0 )
  {
    v1 = 0;
    v2 = dword_10065CB0;
    do
    {
      v3 = *(int *)(v2 + 12);
      v4 = *(int *)(v2 + 4);
      if ( *(int *)(v3 + 12) != 0 )
      {
        do
        {
          v5 = *(int *)(v3 + 12);
          v6 = *(int *)(v3 + 4) + (v4 + *(int *)(v5 + 4)) / 2;
          v4 = *(int *)(v3 + 4);
          *(int *)(v3 + 4) = v6 / 2;
          v3 = v5;
        }
        while ( *(int *)(v5 + 12) != 0 );
        v0 = dword_10029720;
        v2 = dword_10065CB0;
      }
      ++v1;
    }
    while ( v1 < v0 );
  }
}

// ---- 1000bb60 sub_1000BB60
int sub_1000BB60()
{
  double i; // st7
  int v1; // esi
  int v2; // edi
  int result; // eax
  int v4; // esi
  int v5; // edi

  for ( i = flt_100232B8; i > 0.5; i = i - 1.0 )
    ;
  for ( ; i < -0.5; i = i + 1.0 )
    ;
  if ( i <= 0.0 )
  {
    v4 = *(int *)(dword_1002F73C + 8);
    if ( *(int *)(v4 + 8) != 0 )
    {
      do
      {
        v5 = *(int *)(v4 + 8);
        *(int *)(v4 + 4) += (__int64)((double)(*(int *)(v4 + 4) - *(int *)(v5 + 4)) * i);
        v4 = v5;
      }
      while ( *(int *)(v5 + 8) != 0 );
    }
    result = *(int *)(v4 + 4) + (__int64)((double)*(int *)(v4 + 4) * i);
    *(int *)(v4 + 4) = result;
  }
  else
  {
    v1 = *(int *)(dword_10065CB0 + 12);
    if ( *(int *)(v1 + 12) != 0 )
    {
      do
      {
        v2 = *(int *)(v1 + 12);
        *(int *)(v1 + 4) += (__int64)((double)(*(int *)(v2 + 4) - *(int *)(v1 + 4)) * i);
        v1 = v2;
      }
      while ( *(int *)(v2 + 12) != 0 );
    }
    result = *(int *)(v1 + 4) + (__int64)((double)(16 * dword_10029700 - *(int *)(v1 + 4)) * i);
    *(int *)(v1 + 4) = result;
  }
  return result;
}

// ---- 1000bc80 sub_1000BC80
int sub_1000BC80()
{
  int v0; // esi
  int v1; // edi
  int result; // eax
  int i; // edx
  int v4; // edx
  int j; // ecx

  v0 = dword_1002F750;
  v1 = dword_10065CB0;
  result = 0;
  dword_10029710 = 0;
  for ( i = *(int *)(dword_10065CB0 + 12); i != 0; i = *(int *)(v1 + 12) )
  {
    v4 = *(int *)(v1 + 4) + ((*(int *)(i + 4) - *(int *)(v1 + 4)) >> 1);
    for ( j = *(int *)(v0 + 4 * result); (j & 0x7FFFFFFF) < v4; j = *(int *)(dword_1002F750 + 4 * result) )
    {
      *(int *)(v0 + 4 * result) = j & 0x80000000;
      *(int *)(dword_1002F750 + 4 * dword_10029710) += *(int *)(v1 + 4);
      v0 = dword_1002F750;
      result = dword_10029710 + 1;
      dword_10029710 = result;
    }
    v1 = *(int *)(v1 + 12);
  }
  if ( result < dword_1002F738 )
  {
    while ( 1 )
    {
      *(int *)(v0 + 4 * result) &= 0x80000000;
      *(int *)(dword_1002F750 + 4 * dword_10029710) += *(int *)(v1 + 4);
      result = ++dword_10029710;
      if ( dword_10029710 >= dword_1002F738 )
        break;
      v0 = dword_1002F750;
    }
  }
  return result;
}

// ---- 1000bd50 sub_1000BD50
int __cdecl sub_1000BD50(int a1, int a2, int a3, int a4)
{
  int v4; // ebp
  int v5; // esi
  int v6; // edi
  int i; // ebx
  int v8; // esi

  v4 = a1;
  v5 = a2 - a1;
  if ( a2 - a1 > a3 )
  {
    v6 = sub_1000D3B0(v5 + (a3 >> 1), a3);
    for ( i = sub_1000D3B0(v5, v6); 16 * dword_100232C8 <= i; i = sub_1000D3B0(v5, v6) )
      ++v6;
    v8 = 0;
    if ( v6 > 0 )
    {
      while ( sub_1000CDE0(v4, 0x8000, a4) != 0 )
      {
        v4 += i;
        if ( ++v8 >= v6 )
          return sub_1000CDE0(a2, 0x8000, a4) != 0 ? 0 : -3;
      }
      return -3;
    }
    return sub_1000CDE0(a2, 0x8000, a4) != 0 ? 0 : -3;
  }
  if ( 2 * v5 <= a3 || sub_1000CDE0(a1, 0x8000, a4) != 0 )
    return sub_1000CDE0(a2, 0x8000, a4) != 0 ? 0 : -3;
  return -3;
}

// ---- 1000be20 sub_1000BE20
int __cdecl sub_1000BE20(int a1, int a2, int a3, int a4)
{
  int v4; // ebx
  int v5; // ebp
  signed int v7; // eax
  int v9; // eax
  int v10; // eax

  v4 = a2;
  v5 = a1;
  v7 = a2 - a1;
  if ( a2 - a1 >= 17632 )
  {
    while ( v7 >= (int)(((a3 + a4) >> 10) & 0xFFFFFFFC) )
    {
      if ( a3 > 0 )
      {
        if ( sub_1000CDE0(v5, dword_10065C9C, 7) == 0 )
          return -3;
        v9 = sub_1000BF50(v5, 1, a3);
        v5 += v9 >> 12;
        a3 = sub_1000BF20(v9, dword_10035C44);
      }
      if ( a4 > 0 )
      {
        if ( sub_1000CDE0(v4, dword_10065C9C, 7) == 0 )
          return -3;
        v10 = sub_1000BF50(v4, -1, a4);
        v4 -= v10 >> 12;
        a4 = sub_1000BF20(v10, dword_10035C44);
      }
      if ( a3 == 0 && a4 == 0 )
        return sub_1000BD50(v5, v4, dword_10029728, word_10065C84);
      v7 = v4 - v5;
      if ( v4 - v5 < 17632 )
        return sub_1000C090(v5, v4, a3, a4);
    }
  }
  return sub_1000C090(v5, v4, a3, a4);
}

// ---- 1000c090 sub_1000C090
int __cdecl sub_1000C090(int a1, int a2, int a3, int a4)
{
  int v8; // eax
  int v9; // eax
  int v10; // eax
  int v12; // eax
  int v13; // [esp+20h] [ebp+10h]

  while ( 1 )
  {
    v8 = (a3 + a4) >> 13;
    v13 = a3;
    if ( a2 - a1 < 4 * v8 )
      break;
    if ( a3 > 0 )
    {
      if ( sub_1000CDE0(a1, dword_10065C9C, 7) == 0 )
        return -3;
      v9 = sub_1000BF50(a1, 1, a3);
      a3 = v9;
      a1 += v9 >> 12;
      if ( a1 > a2 )
        a1 = a2;
      v13 = sub_1000BF20(v9, a4);
    }
    if ( a4 <= 0 || a1 >= a2 )
    {
      v10 = a4;
    }
    else
    {
      if ( sub_1000CDE0(a2, dword_10065C9C, 7) == 0 )
        return -3;
      a4 = sub_1000BF50(a2, -1, a4);
      a2 -= a4 >> 12;
      if ( a1 > a2 )
        a2 = a1;
      v10 = sub_1000BF20(a4, a3);
    }
    if ( v13 == 0 || v10 == 0 )
    {
      v12 = (a3 + a4) >> 1;
      if ( a3 == 0 )
        v12 = a4;
      if ( a4 == 0 )
        v12 = a3;
      return sub_1000BD50(a1, a2, v12 >> 12, 7);
    }
    a4 = v10;
    a3 = v13;
  }
  if ( a3 == 0 || a4 == 0 )
    v8 *= 2;
  if ( v8 != 0 )
    return sub_1000BD50(a1, a2, v8, 7);
  else
    return sub_1000BD50(a1, a2, dword_10029728, word_10065C84);
}

// ---- 1000c1e0 sub_1000C1E0
int __cdecl sub_1000C1E0(int a1, int a2, int a3, int a4)
{
  int v4; // eax
  int v6; // [esp-Ch] [ebp-Ch]

  v6 = sub_100097D0(a2);
  v4 = sub_100097D0(a1);
  return sub_1000BE20(v4, v6, a3, a4);
}

// ---- 1000c210 sub_1000C210
int __cdecl sub_1000C210(_WORD a1)
{
  return a1;
}

// ---- 1000c220 sub_1000C220
int __cdecl sub_1000C220(int a1)
{
  int result; // eax
  int v2; // esi

  result = 0;
  if ( a1 > 0 )
  {
    v2 = dword_10065C9C;
    if ( a1 > 6553 )
      v2 += sub_1000D3B0((a1 - 6553) * (dword_10065C88 - dword_10065C9C), 26215);
    return v2;
  }
  return result;
}

// ---- 1000c260 sub_1000C260
int __cdecl sub_1000C260(int a1)
{
  int result; // eax

  result = 0;
  if ( a1 > 0 )
  {
    result = 6553;
    if ( a1 > dword_10065C9C )
    {
      result = sub_1000D3B0(26215 * (a1 - dword_10065C9C), dword_10065C88 - dword_10065C9C) + 6553;
      if ( result > 0x8000 )
        return 0x8000;
    }
  }
  return result;
}

// ---- 1000c2c0 sub_1000C2C0
_DWORD *__cdecl sub_1000C2C0(double *a1, int a2, int a3, _DWORD *a4)
{
  int v4; // edi
  int v5; // ebp
  int v7; // esi
  unsigned int v8; // edx
  int v10; // [esp+10h] [ebp+8h]

  v4 = 0;
  v5 = 0;
  if ( a3 <= 0 )
  {
    *a4 = 0;
    a4[1] = 0;
    return a4;
  }
  else
  {
    v10 = 8 * a2;
    do
    {
      v7 = (__int64)a1[-(int)(v10 / 8)] - (__int64)*a1;
      ++a1;
      v8 = v7 * v7 + v4;
      v4 = (_WORD)(v7 * v7 + v4);
      v5 += HIWORD(v8);
      --a3;
    }
    while ( a3 != 0 );
    *a4 = v4;
    a4[1] = v5;
    return a4;
  }
}

// ---- 1000c340 sub_1000C340
_DWORD *__cdecl sub_1000C340(double *a1, int a2, _DWORD *a3)
{
  int v3; // ebp
  int v4; // esi
  int v5; // ebx
  __int64 v7; // rax

  v3 = a2;
  v4 = 0;
  v5 = 0;
  if ( a2 <= 0 )
  {
    *a3 = 0;
    a3[1] = 0;
    return a3;
  }
  else
  {
    do
    {
      v7 = (__int64)*a1++;
      HIDWORD(v7) = v7 * v7 + v4;
      v4 = (_WORD)(v7 * v7 + v4);
      v5 += HIWORD(HIDWORD(v7));
      --v3;
    }
    while ( v3 != 0 );
    *a3 = v4;
    a3[1] = v5;
    return a3;
  }
}

// ---- 1000c390 sub_1000C390
int __cdecl sub_1000C390(int a1, int a2, int a3, int a4)
{
  char frame_[32] __attribute__((aligned(8)));
#define v6 (*(_QWORD *)(frame_ + 0))
#define v7 (*(_QWORD *)(frame_ + 8))
#define v8 (*(int *)(frame_ + 16))
#define v9 (*(int *)(frame_ + 20))
#define v10 (*(_QWORD *)(frame_ + 24))
  int v4; // esi






  v4 = 1;
  sub_1000C480(a1, a2, a3, &v7, &v6);
  sub_1000D1D0(&v8, &v7, &v6);
  if ( a4 != 0 )
  {
    if ( v9 == 0 && v8 == 0 )
      return sub_1000C6E0(-32768);
    v10 = v6;
  }
  else
  {
    if ( v9 == 0 && v8 == 0 )
      return -32768;
    if ( v7 < v6 )
    {
      v4 = -1;
      sub_1000D210(&v10, &v6, &v7);
    }
    else
    {
      sub_1000D210(&v10, &v7, &v6);
    }
  }
  return v4 * sub_1000D250(&v10, &v8, 0x8000);
}
#undef v6
#undef v7
#undef v8
#undef v9
#undef v10


// ---- 1000c480 sub_1000C480
_DWORD *__cdecl sub_1000C480(__int16 *a1, int a2, int a3, unsigned int *a4, _DWORD *a5)
{
  char frame_[8] __attribute__((aligned(8)));
#define v15 (*(unsigned int *)(frame_ + 4))
  int v5; // ebp
  unsigned int v6; // ecx
  int v7; // edx
  int v9; // esi
  int v10; // eax
  unsigned int v11; // eax
  unsigned int v12; // esi
  bool v13; // zf

  int v16; // [esp+10h] [ebp+8h]

  v5 = 0;
  v6 = 0;
  v7 = 0;
  v15 = 0;
  if ( a3 > 0 )
  {
    v16 = 2 * a2;
    do
    {
      v9 = *a1;
      v10 = a1[-(int)(v16 / 2)];
      ++a1;
      v6 += (v9 + v10) * (v9 + v10);
      v11 = (v10 - v9) * (v10 - v9) + v7;
      v7 = (_WORD)v11;
      v5 += HIWORD(v11);
      v12 = HIWORD(v6) + v15;
      v6 = (_WORD)v6;
      v13 = a3 == 1;
      v15 = v12;
      --a3;
    }
    while ( !v13 );
  }
  *a4 = v6;
  a4[1] = v15;
  a5[1] = v5;
  *a5 = v7;
  return a5;
}
#undef v15


// ---- 1000c520 sub_1000C520
int __cdecl sub_1000C520(int a1, int a2, int a3, int a4)
{
  char frame_[32] __attribute__((aligned(8)));
#define v6 (*(_QWORD *)(frame_ + 0))
#define v7 (*(_QWORD *)(frame_ + 8))
#define v8 (*(_QWORD *)(frame_ + 16))
#define v9 ((_DWORD *)(frame_ + 24))
  int v4; // edi





  v4 = 1;
  sub_1000C610(a1, a2 >> 2, a3 >> 2, &v7, &v6);
  if ( a4 != 0 )
  {
    v8 = v6;
  }
  else if ( v7 < v6 )
  {
    v4 = -1;
    sub_1000D210(&v8, &v6, &v7);
  }
  else
  {
    sub_1000D210(&v8, &v7, &v6);
  }
  sub_1000D1D0(v9, &v7, &v6);
  if ( v9[0] != 0 || v9[1] != 0 )
    return v4 * sub_1000D250(&v8, v9, 0x8000);
  else
    return a4 != 0 ? 0x8000 : -32768;
}
#undef v6
#undef v7
#undef v8
#undef v9


// ---- 1000c610 sub_1000C610
unsigned int *__cdecl sub_1000C610(double *a1, int a2, int a3, unsigned int *a4, unsigned int *a5)
{
  char frame_[24] __attribute__((aligned(8)));
#define v13 (*(unsigned int *)(frame_ + 0))
#define v14 (*(unsigned int *)(frame_ + 4))
#define i (*(int *)(frame_ + 8))
  unsigned int v5; // esi
  unsigned int v6; // edi
  double v8; // st7
  double v9; // st6
  unsigned int v10; // eax
  unsigned int v11; // eax




  v5 = 0;
  v6 = 0;
  v13 = 0;
  v14 = 0;
  if ( a3 > 0 )
  {
    for ( i = a3; i != 0; --i )
    {
      v8 = a1[-a2];
      v9 = *a1;
      v5 += (__int64)((v9 + v8) * (v9 + v8));
      v6 += (__int64)((v8 - v9) * (v8 - v9));
      v10 = HIWORD(v6) + v14;
      v6 = (_WORD)v6;
      v14 = v10;
      v11 = HIWORD(v5) + v13;
      v5 = (_WORD)v5;
      v13 = v11;
      ++a1;
    }
  }
  *a4 = v5;
  a4[1] = v13;
  *a5 = v6;
  a5[1] = v14;
  return a5;
}
#undef v13
#undef v14
#undef i


// ---- 1000c6e0 sub_1000C6E0
int __cdecl sub_1000C6E0(int a1)
{
  return (0x8000 - a1) >> 1;
}

// ---- 1000c6f0 sub_1000C6F0
int __cdecl sub_1000C6F0(int a1)
{
  return 0x8000 - 2 * a1;
}

// ---- 1000c700 sub_1000C700
int __cdecl sub_1000C700(int a1, int a2, int a3, int *a4)
{
  int result; // eax
  int v5; // ecx

  if ( a1 > a2 )
  {
    if ( a2 < a3 )
    {
      v5 = a3 + a1 - 2 * a2;
      if ( v5 != 0 )
      {
        result = sub_1000D3B0((a1 - a3) << 16, 2 * v5);
        *a4 = a2 - (((a1 - a3) * result) >> 18);
        if ( a2 - (((a1 - a3) * result) >> 18) < 0 )
          *a4 = 0;
      }
      else
      {
        return 0;
      }
    }
    else
    {
      *a4 = a3;
      return 0x10000;
    }
  }
  else
  {
    *a4 = a1;
    return -65536;
  }
  return result;
}

// ---- 1000c780 sub_1000C780
int __cdecl sub_1000C780(unsigned int *a1, unsigned int *a2, unsigned int *a3)
{
  char frame_[32] __attribute__((aligned(8)));
#define v9 (*(unsigned int *)(frame_ + 0))
#define v10 (*(int *)(frame_ + 4))
#define v11 ((_DWORD *)(frame_ + 8))
#define v12 (*(int *)(frame_ + 16))
#define v13 (*(int *)(frame_ + 20))
#define v14 (*(_QWORD *)(frame_ + 24))
  int v4; // ebx
  int v5; // edi
  unsigned int v6; // ecx
  unsigned int v7; // edx
  unsigned int v8; // ecx







  if ( *(_QWORD *)a1 < *(_QWORD *)a2 )
  {
    *a2 = *a1;
    a2[1] = a1[1];
    return -65536;
  }
  else if ( *(_QWORD *)a3 < *(_QWORD *)a2 )
  {
    *a2 = *a3;
    a2[1] = a3[1];
    return 0x10000;
  }
  else
  {
    sub_1000D1D0(&v9, a3, a1);
    sub_1000D1D0(&v14, a2, a2);
    sub_1000D210(v11, &v9, &v14);
    if ( v11[1] != 0 || v11[0] != 0 )
    {
      if ( *(_QWORD *)a3 < *(_QWORD *)a1 )
      {
        sub_1000D210(&v12, a1, a3);
        v4 = 1;
      }
      else
      {
        sub_1000D210(&v12, a3, a1);
        v4 = -1;
      }
      sub_1000D1D0(&v9, v11, v11);
      v5 = sub_1000D250(&v12, &v9, 0x10000);
      v10 = v13 * v5;
      v9 = (unsigned int)(v12 * v5) >> 16;
      v6 = ((v9 + (_WORD)(v13 * v5)) >> 16) + ((unsigned int)(v13 * v5) >> 16);
      v7 = a2[1];
      HIDWORD(v14) = v6 >> 2;
      LODWORD(v14) = (((v6 & 3) << 16) + (_WORD)(((unsigned int)(v12 * v5) >> 16) + v13 * v5)) >> 2;
      if ( __PAIR64__(v7, *a2) < v14 )
      {
        a2[1] = 0;
        *a2 = 0;
      }
      else
      {
        sub_1000D210(&v9, a2, &v14);
        v8 = v9;
        a2[1] = v10;
        *a2 = v8;
      }
      return v4 * v5;
    }
    else
    {
      return 0;
    }
  }
}
#undef v9
#undef v10
#undef v11
#undef v12
#undef v13
#undef v14


// ---- 1000c940 sub_1000C940
int __cdecl sub_1000C940(int a1, int a2)
{
  char frame_[16] __attribute__((aligned(8)));
#define v14 (*(int *)(frame_ + 0))
#define v15 (*(int *)(frame_ + 4))
#define v16 (*(int *)(frame_ + 8))
#define v17 (*(int *)(frame_ + 12))
  char v2; // dl
  int result; // eax
  int v4; // ebx
  int v5; // esi
  signed int v6; // esi
  int v7; // eax
  _WORD *v8; // ebp
  _DWORD *v9; // edi
  int v10; // edx
  int v11; // ecx
  int v12; // ebx
  unsigned int v13; // eax




  int v18; // [esp+24h] [ebp+4h]

  v17 = 0;
  v16 = 0;
  v2 = byte_1003576C
     + (char)(100 * (sub_100097D0(dword_100232CC) >> 4) / (unsigned int)dword_10029700)
     * (byte_100201EC - byte_1003576C)
     / 100;
  if ( v2 > byte_10029714 )
  {
    byte_10029714 = v2;
    if ( dword_10035770 != nullptr )
      ((int (*)())(uintptr_t)(unsigned)dword_10035770)(v2);
  }
  sub_100097D0(a1);
  result = 1;
  if ( dword_100232D0 == 1 )
  {
    dword_100232D0 = 2;
    return result;
  }
  v4 = dword_100232C8;
  if ( 12288 - dword_100232C8 >= a1 >> 4 )
    v5 = (a1 - 32 * dword_100232C8) >> 4;
  else
    v5 = 12288 - 2 * dword_100232C8 - dword_100232C8;
  v6 = v5 & 0xFFFFFFFC;
  v7 = 2 * (v6 >> 2);
  v8 = &unk_100232D8;
  v9 = &unk_10029738;
  v10 = 4;
  v14 = 0;
  if ( 12288 - v6 > 0 )
  {
    v15 = 12288 - v6;
    v14 = 12288 - v6;
    do
    {
      *v8 = v8[v6];
      if ( v10 >= 4 )
      {
        *v9 = v9[v7];
        v9[1] = v9[v7 + 1];
        v9 += 2;
        v10 = 0;
      }
      ++v10;
      ++v8;
      --v15;
    }
    while ( v15 != 0 );
  }
  v11 = dword_100232CC;
  if ( a2 == 0 && dword_100232CC < v6 )
  {
    v12 = 16 * (v6 + v4);
    if ( sub_1000C1E0(dword_100232CC + dword_10029728, v12, 0, 0) != 0 )
      return -3;
    v11 = dword_10029728 + v12;
    v4 = dword_100232C8;
  }
  dword_100232CC = v11 - 16 * v6;
  v18 = a1 - 16 * v6;
  dword_100294D8 -= 16 * v6;
  dword_100296E0 += v6;
  v13 = dword_100296E0 + 12288;
  if ( dword_100296E0 + 12288 <= (unsigned int)(dword_10029700 - v4) )
  {
    sub_1000CBE0(v8, v9, v14, 12288);
    goto LABEL_23;
  }
  if ( v13 > v4 + dword_10029700 )
  {
    v16 = 1;
    v17 = v13 - v4 - dword_10029700;
  }
  sub_1000A4C0(v14, 12288 - v17, v16);
  if ( v16 == 0 )
  {
LABEL_23:
    dword_10029724 = sub_10009800();
    if ( dword_10029724 <= v18 )
    {
      while ( ++dword_10029710 != dword_1002F738 )
      {
        dword_10029724 = sub_10009800();
        if ( dword_10029724 > v18 )
          return 2;
      }
    }
    return 2;
  }
  dword_10029724 = sub_100097E0(*(_DWORD *)(dword_1002F750 + 4 * dword_1002F738 - 4) & 0x7FFFFFFF);
  dword_100232D0 = 1;
  return 2;
}
#undef v14
#undef v15
#undef v16
#undef v17


// ---- 1000cbe0 sub_1000CBE0
int __cdecl sub_1000CBE0(_WORD *a1, double *a2, int a3, int a4)
{
  int v4; // esi
  int result; // eax
  int v8; // ebx

  v4 = a3 & 3;
  if ( (a3 & 3) == 0 )
    v4 = 4;
  result = a4;
  if ( a3 < a4 )
  {
    v8 = a4 - a3;
    result = dword_100296F8;
    do
    {
      *a1 = ((int (*)())(uintptr_t)(unsigned)dword_10029708)(result);
      if ( v4 >= 4 )
      {
        *a2++ = ((double (*)())(uintptr_t)(unsigned)dword_10029718)(dword_100296F8);
        v4 = 0;
      }
      ++v4;
      ++a1;
      result = dword_100296F8 + 2 * dword_1002971C;
      --v8;
      dword_100296F8 = result;
    }
    while ( v8 != 0 );
  }
  return result;
}

// ---- 1000cc60 sub_1000CC60
int __cdecl sub_1000CC60(int a1, __int16 a2, char a3)
{
  int result; // eax
  int *v4; // ecx
  int v5; // edx

  result = sub_1000CCF0();
  if ( result != 0 )
  {
    *(_WORD *)(result + 2) = a2;
    *(int *)(result + 4) = a1;
    *(_BYTE *)result = a3;
    *(_BYTE *)(result + 1) = 0;
    v4 = (int *)dword_1002F73C;
    if ( dword_1002F73C == 0 )
      goto LABEL_7;
    while ( v4[1] > a1 )
    {
      v4 = (int *)v4[2];
      if ( v4 == nullptr )
      {
        v5 = dword_10065CB0;
        goto LABEL_9;
      }
    }
    if ( v4 != nullptr )
      v5 = v4[3];
    else
LABEL_7:
      v5 = dword_10065CB0;
LABEL_9:
    *(int *)(result + 8) = v4;
    *(int *)(result + 12) = v5;
    if ( v4 != nullptr )
      v4[3] = result;
    else
      dword_10065CB0 = result;
    if ( v5 != 0 )
      *(int *)(v5 + 8) = result;
    else
      dword_1002F73C = result;
    ++dword_10065C8C;
  }
  return result;
}

// ---- 1000ccf0 sub_1000CCF0
int *sub_1000CCF0()
{
  int v0; // ecx
  int *result; // eax
  int v2; // esi
  int i; // eax
  int v4; // edi

  v0 = dword_1002F748;
  if ( dword_1002F748 >= (unsigned int)dword_100296E8 )
  {
    if ( byte_1003576D != 0 )
    {
      dword_1002F74C = -3;
      return nullptr;
    }
    v2 = dword_1003575C;
    for ( i = *(_DWORD *)(dword_1003575C + 4); i != 0; i = *(_DWORD *)(i + 4) )
      v2 = i;
    result = (int *)sub_100059E0(16 * dword_100296E8);
    v4 = (int)result;
    if ( result == nullptr )
    {
      dword_1002F74C = -1;
      return result;
    }
    result = (int *)sub_100059E0(8);
    *(_DWORD *)(v2 + 4) = result;
    if ( result == nullptr )
    {
      dword_1002F74C = -1;
      return result;
    }
    *result = v4;
    result[1] = 0;
    dword_100232B0 = v4;
    v0 = 0;
  }
  dword_1002F748 = v0 + 1;
  ++dword_1002F740;
  return (int *)(dword_100232B0 + 16 * v0);
}

// ---- 1000cdb0 sub_1000CDB0
int __cdecl sub_1000CDB0(int a1, int a2)
{
  int v2; // eax
  int v3; // eax
  __int16 v5; // [esp-8h] [ebp-8h]

  v2 = sub_1000C6F0(a2);
  v5 = sub_1000C220(v2);
  v3 = sub_100097D0(a1);
  return sub_1000CC60(v3, v5, 7);
}

// ---- 1000cde0 sub_1000CDE0
int __cdecl sub_1000CDE0(int a1, __int16 a2, char a3)
{
  return sub_1000CC60(a1, a2, a3);
}

// ---- 1000ce00 sub_1000CE00
int __cdecl sub_1000CE00(int a1, int *a2)
{
  char frame_[40] __attribute__((aligned(8)));
#define v9 (*(_QWORD *)(frame_ + 0))
#define v10 (*(_QWORD *)(frame_ + 8))
#define v11 (*(_QWORD *)(frame_ + 16))
#define v12 ((_DWORD *)(frame_ + 24))
#define v13 (*(_QWORD *)(frame_ + 32))
  int v2; // ebx
  int v3; // esi
  int v4; // ebp
  int v5; // esi
  _QWORD i; // kr00_8
  int v7; // esi






  v2 = (*a2 + 0x8000) >> 16;
  v3 = (*a2 + 0x8000) >> 18;
  v4 = v3;
  sub_100097D0(a1);
  dword_10035774 = (int)&unk_100232D8 + 2 * ((a1 + 8) >> 4);
  dword_10035778 = (int)&unk_10029738 + 8 * ((a1 + 8) >> 6);
  sub_1000C2C0((double *)dword_10035778, v3, v3, &v10);
  sub_1000C2C0((double *)dword_10035778, v3 + 1, v3, &v9);
  sub_1000C340((double *)dword_10035778, v3, v12);
  if ( v12[1] == 0 || v12[0] == 0 )
    return 0x8000;
  sub_1000D330(&v13, v12, dword_10035760, 0x8000);
  if ( v10 < v9 )
  {
    if ( v13 < v10 || 4 * v3 <= dword_100296F4 )
    {
      *a2 = sub_1000AD00(dword_10035778, v2, (int)&v10, (int)v12);
    }
    else
    {
      v7 = v3 - 1;
      while ( 1 )
      {
        sub_1000C2C0((double *)dword_10035778, v7, v4, &v11);
        if ( v11 >= v10 )
          break;
        --v7;
        v9 = v10;
        v10 = v11;
        if ( 4 * v7 <= dword_100296F4 )
        {
          ++v7;
          break;
        }
      }
      *a2 = 4 * (((v7 + 1) << 16) + sub_1000C780((unsigned int *)&v11, (unsigned int *)&v10, (unsigned int *)&v9));
    }
    v11 = v10;
  }
  else
  {
    if ( v13 < v9 )
    {
      *a2 = sub_1000AD00(dword_10035778, v2, (int)&v9, (int)v12);
    }
    else
    {
      v5 = v3 + 2;
      sub_1000C2C0((double *)dword_10035778, v5, v4, &v11);
      for ( i = v9; v11 < i; i = v11 )
      {
        v10 = i;
        ++v5;
      }
      v9 = i;
      *a2 = 4 * (sub_1000C780((unsigned int *)&v10, (unsigned int *)&v9, (unsigned int *)&v11) + (v5 << 16) - 0x10000);
    }
    v11 = v9;
  }
  if ( *a2 > dword_100232C8 << 16 )
    *a2 = dword_100232C8 << 16;
  return sub_1000D0B0(&v11, v12);
}
#undef v9
#undef v10
#undef v11
#undef v12
#undef v13


// ---- 1000d0b0 sub_1000D0B0
int __cdecl sub_1000D0B0(int a1, int a2)
{
  int result; // eax

  result = sub_1000D250(a1, a2, 0x8000);
  if ( result >= 0x8000 )
    return 0x8000;
  return result;
}

// ---- 1000d0e0 nullsub_2
void nullsub_2()
{
  ;
}

// ---- 1000d130 sub_1000D130
int __cdecl sub_1000D130(int a1, int a2)
{
  int result; // eax
  int v3; // esi

  result = a1;
  if ( a1 != 0 )
  {
    do
    {
      if ( *(int *)(result + 4) < a2 )
        break;
      v3 = *(int *)(result + 8);
      sub_1000D0F0(result);
      result = v3;
    }
    while ( v3 != 0 );
  }
  return result;
}

// ---- 1000d160 sub_1000D160
int *__cdecl sub_1000D160(int a1, __int16 a2, char a3, int a4)
{
  int *result; // eax
  int v5; // esi

  result = sub_1000CCF0();
  if ( result != nullptr )
  {
    v5 = dword_10065CB0;
    if ( a4 != 0 )
      v5 = *(int *)(a4 + 12);
    ++dword_10065C8C;
    *(_BYTE *)result = a3;
    *((_WORD *)result + 1) = a2;
    *((_BYTE *)result + 1) = 0;
    result[1] = a1;
    result[2] = a4;
    result[3] = v5;
    if ( a4 != 0 )
      *(int *)(a4 + 12) = result;
    else
      dword_10065CB0 = (int)result;
    if ( v5 != 0 )
      *(int *)(v5 + 8) = result;
    else
      dword_1002F73C = (int)result;
  }
  return result;
}

// ---- 1000d1d0 sub_1000D1D0
unsigned int *__cdecl sub_1000D1D0(unsigned int *a1, _DWORD *a2, _DWORD *a3)
{
  int v4; // esi
  unsigned int v5; // ecx
  unsigned int v6; // edx
  unsigned int v7; // ecx

  v4 = a3[1] + a2[1];
  a1[1] = v4;
  v5 = *a3 + *a2;
  *a1 = v5;
  v6 = HIWORD(v5) + v4;
  v7 = (_WORD)*a1;
  a1[1] = v6;
  *a1 = v7;
  return a1;
}

// ---- 1000d210 sub_1000D210
int __cdecl sub_1000D210(int *a1, int *a2, int *a3)
{
  int v3; // eax
  int v4; // edx
  int result; // eax

  a1[1] = a2[1] - a3[1];
  v3 = *a2;
  v4 = *a3;
  if ( *a2 < (unsigned int)*a3 )
  {
    *a1 = v3 - v4 + 0x10000;
    result = a1[1] - 1;
    a1[1] = result;
  }
  else
  {
    result = v3 - v4;
    *a1 = result;
  }
  return result;
}

// ---- 1000d250 sub_1000D250
int __cdecl sub_1000D250(_DWORD *a1, _DWORD *a2, int a3)
{
  unsigned int v3; // ecx
  int v4; // eax
  int v5; // edi
  unsigned int i; // ebx
  int j; // esi
  int v8; // eax
  int v9; // ecx
  int k; // edx

  v3 = a1[1];
  v4 = 0;
  v5 = 0;
  for ( i = a2[1]; v3 >= 0x8000; ++v4 )
    v3 >>= 1;
  for ( j = (*a1 >> v4) + (a1[1] << (16 - v4)); i >= 0x8000; ++v5 )
    i >>= 1;
  v8 = v4 - v5;
  v9 = a3;
  for ( k = (*a2 >> v5) + (a2[1] << (16 - v5)); v9 > 1; ++v8 )
    v9 >>= 1;
  for ( ; k < 0x40000000; j *= 2 )
  {
    if ( j >= 0x40000000 )
      break;
    k *= 2;
  }
  if ( v8 > 0 )
    return sub_1000D3B0(j, (k >> (v8 - 1) >> 1) + ((k >> (v8 - 1)) & 1));
  if ( v8 < 0 )
    j = (j >> (-1 - v8) >> 1) + ((j >> (-1 - v8)) & 1);
  return sub_1000D3B0(j, k);
}

// ---- 1000d330 sub_1000D330
int __cdecl sub_1000D330(_DWORD *a1, int a2, int a3, unsigned int a4)
{
  unsigned int v4; // eax
  char i; // bl
  int v6; // edx
  int result; // eax

  v4 = a4;
  for ( i = 0; v4 > 1; ++i )
    v4 >>= 1;
  v6 = (_WORD)(a3 * *(_WORD *)a2) >> i;
  result = (_WORD)(v6
                            + ((((unsigned int)(a3 * *(_DWORD *)a2) >> 16)
                              + (_WORD)a3 * (_WORD)*(_DWORD *)(a2 + 4)) << (16 - i)));
  a1[1] = ((unsigned int)(v6
                        + ((_WORD)(((unsigned int)(a3 * *(_DWORD *)a2) >> 16) + a3 * *(_DWORD *)(a2 + 4)) << (16 - i))) >> 16)
        + ((((((unsigned int)(a3 * *(_DWORD *)a2) >> 16) + a3 * (_WORD)*(_DWORD *)(a2 + 4)) >> 16)
          + a3 * HIWORD(*(_DWORD *)(a2 + 4))) << (16 - i));
  *a1 = result;
  return result;
}

// ---- 1000d3b0 sub_1000D3B0
int __cdecl sub_1000D3B0(int a1, int a2)
{
  int v2; // eax
  int v3; // ebx
  int v4; // edi
  bool v5; // zf
  bool v6; // sf
  int v7; // esi
  int v9; // eax
  int v10; // edx
  int v11; // eax
  int i; // ebx
  int v13; // [esp+10h] [ebp+4h]

  v2 = a2;
  v3 = a1;
  v4 = 0;
  v5 = a1 == 0;
  v6 = a1 < 0;
  v7 = a1;
  v13 = 1;
  if ( v5 )
    return 0;
  if ( v6 )
  {
    v13 = -1;
    v7 = -v3;
    v3 = -v3;
  }
  for ( ; v7 < 0x40000000; --v4 )
    v7 *= 2;
  if ( a2 < 0x40000000 )
  {
    do
    {
      v2 *= 2;
      ++v4;
    }
    while ( v2 < 0x40000000 );
  }
  v9 = v2 >> 19;
  if ( 24 - v4 < 32 )
  {
    v10 = ((12288 - 2 * v9) * (0x2000 - ((v9 * (12288 - 2 * v9)) >> 12))) >> 12;
    v11 = ((v7 >> 19) * ((v10 * (0x2000 - ((v9 * v10) >> 12))) >> 12)) >> (24 - v4);
  }
  else
  {
    v11 = 0;
  }
  for ( i = v3 - a2 * (v11 + 1); i >= 0; i -= a2 )
    ++v11;
  return v13 * v11;
}

// ---- 1000d4d0 sub_1000D4D0
int __cdecl sub_1000D4D0(int (__cdecl *a1)(int), int a2, int a3)
{
  int result; // eax

  dword_10035770 = a1;
  result = a3;
  if ( a3 > a2 )
  {
    byte_1003576C = a2;
    byte_100201EC = a3;
  }
  return result;
}

// ---- 1000d520 sub_1000D520
int __cdecl sub_1000D520(int a1, int a2, int a3)
{
  if ( a3 < 1 || a3 > 2 )
    return -5;
  dword_1003578C = a1;
  dword_10035780 = a2;
  dword_10035794 = 0;
  dword_10035788 = a3;
  dword_10035790 = 0;
  dword_10035784 = 0;
  sub_10010840(a2);
  return 1;
}

// ---- 1000d570 sub_1000D570
int sub_1000D570()
{
  int v0; // ecx
  int v1; // eax
  int v2; // esi

  v0 = dword_10035794;
  if ( dword_10035794 != 0 )
  {
    v1 = *(int *)(dword_10035794 + 24);
    if ( v1 != 0 )
    {
      do
      {
        v2 = *(int *)(v1 + 16);
        sub_10005A20(v1);
        v1 = v2;
      }
      while ( v2 != 0 );
      v0 = dword_10035794;
    }
    sub_10005A20(v0);
    dword_10035794 = 0;
  }
  nullsub_1(); return;
}

// ---- 1000d5c0 sub_1000D5C0
int __cdecl sub_1000D5C0(int a1)
{
  int result; // eax
  int v2; // ecx

  result = dword_10035794;
  v2 = 0;
  if ( dword_10035794 != 0 )
  {
    for ( result = *(int *)(dword_10035794 + 24); result != 0; ++v2 )
    {
      if ( v2 >= a1 )
        break;
      result = *(int *)(result + 16);
    }
  }
  return result;
}

// ---- 1000d5f0 sub_1000D5F0
int __cdecl sub_1000D5F0(int a1)
{
  char frame_[8] __attribute__((aligned(8)));
#define v13 (*(int *)(frame_ + 0))
#define v14 (*(int *)(frame_ + 4))
  int v2; // edi
  int result; // eax
  int v4; // esi
  int v5; // eax
  int v6; // eax
  int v7; // ebx
  int v8; // eax
  int v9; // edi
  bool v10; // cc
  int v11; // ecx
  int v12; // ecx


  int v15; // [esp+18h] [ebp+4h]

  v2 = 0;
  v14 = 0;
  v13 = 0;
  if ( a1 == 0 || dword_10065CB8 == 0 )
    return -2;
  if ( dword_10035794 != 0 )
    goto LABEL_8;
  dword_10035794 = sub_100059E0(32);
  if ( dword_10035794 == 0 )
    return -1;
  result = sub_1000D7B0(&v13);
  v14 = result;
  if ( result >= 0 )
  {
    v2 = result;
LABEL_8:
    v4 = 4096;
    v5 = v13 + 4096;
    v15 = dword_10065CB8 + 2 * v2;
    if ( dword_10035790 > 0 )
    {
      if ( v5 > dword_10035790 )
        v5 = dword_10035790;
    }
    else
    {
      v5 = dword_10035780;
    }
    sub_1000D920(a1, v5, 0);
    v6 = dword_10035790;
    if ( dword_10035790 >= 4096 )
      v6 = 4096;
    *(int *)(dword_10035794 + 12) = v6;
    result = sub_10010880(dword_10065CB8, dword_10035794);
    if ( result >= 0 && dword_10035780 > 4096 )
    {
      v7 = -8192;
      while ( 1 )
      {
        v8 = v4 >= v2 ? v4 - v2 : 0;
        v9 = v7;
        v4 += 4096;
        v7 -= 0x2000;
        if ( v4 <= dword_10035790 )
        {
          v10 = v13 <= 4096;
          *(int *)(dword_10035794 + 12) = v4;
          v11 = *(int *)(dword_10035794 + 12);
          v12 = v10 ? v13 + v11 : v11 + 4096;
          sub_1000D920(a1, v12, v8);
        }
        else
        {
          *(int *)(dword_10035794 + 12) = dword_10035790;
          sub_1000D920(a1, *(int *)(dword_10035794 + 12), v8);
        }
        result = sub_10010880(v15 + v9, dword_10035794);
        if ( result < 0 || v4 >= dword_10035780 )
          break;
        v2 = v14;
      }
    }
  }
  return result;
}
#undef v13
#undef v14


// ---- 1000d790 sub_1000D790
int sub_1000D790()
{
  int result; // eax

  result = dword_10035794;
  if ( dword_10035794 != 0 )
  {
    result = *(int *)(dword_10035794 + 28);
    if ( result != 0 )
      return *(_WORD *)(result + 2) + 1;
  }
  return result;
}

// ---- 1000d7b0 sub_1000D7B0
int __cdecl sub_1000D7B0(_DWORD *a1)
{
  char frame_[32] __attribute__((aligned(8)));
#define v7 ((_DWORD *)(frame_ + 4))
#define v8 (*(int *)(frame_ + 12))
#define v9 (*(int *)(frame_ + 16))
#define v10 (*(int *)(frame_ + 20))
#define v11 (*(int *)(frame_ + 24))
#define v12 (*(int *)(frame_ + 28))
  int result; // eax
  int v2; // eax
  unsigned int v3; // esi
  int v4; // eax
  int v5; // edx
  int v6; // esi







  if ( dword_10035794 == 0 )
    return -2;
  *(_DWORD *)(dword_10035794 + 24) = sub_100059E0(20);
  v2 = *(_DWORD *)(dword_10035794 + 24);
  if ( v2 == 0 )
    return -1;
  *(_WORD *)(v2 + 2) = 0;
  *(_DWORD *)(v2 + 4) = 0;
  *(_DWORD *)(v2 + 8) = 0;
  *(_BYTE *)v2 = 0;
  *(_DWORD *)(v2 + 12) = 0;
  *(_DWORD *)(v2 + 16) = 0;
  *(_DWORD *)(dword_10035794 + 4) = 0;
  *(_DWORD *)(dword_10035794 + 8) = 0;
  *(_DWORD *)(dword_10035794 + 16) = 0;
  *(_DWORD *)(dword_10035794 + 12) = 0;
  *(_DWORD *)dword_10035794 = 0;
  *(_DWORD *)(dword_10035794 + 20) = 0;
  *(_DWORD *)(dword_10035794 + 28) = v2;
  v3 = (dword_1003578C << 15) / 0xAC44u;
  v4 = sub_1000D900(3308, v3);
  dword_10035790 = dword_10035780 - v4;
  v7[0] = 0;
  v7[1] = v4;
  v7[2] = v8 = sub_1000D900(882, v3);
  v7[3] = v9 = sub_1000D900(441, v3);
  v7[4] = v10 = sub_1000D900(220, v3);
  v7[5] = v11 = sub_1000D900(882, v3);
  v7[6] = v12 = sub_1000D900(500, v3);
  sub_10010FE0(v7);
  v5 = v12;
  v6 = v9;
  *a1 = v8;
  result = v6 + v5 + v10;
  if ( result < v11 )
    return v11;
  return result;
}
#undef v7
#undef v8
#undef v9
#undef v10
#undef v11
#undef v12


// ---- 1000d900 sub_1000D900
signed int __cdecl sub_1000D900(int a1, int a2)
{
  signed int result; // eax

  result = (unsigned int)(a2 * a1) >> 15;
  if ( result > dword_10035780 )
    return dword_10035780;
  return result;
}

// ---- 1000d920 sub_1000D920
int __cdecl sub_1000D920(int a1, int a2, int a3)
{
  _WORD *v3; // edx
  int result; // eax
  __int16 *v5; // esi
  int v6; // edi
  int v7; // ecx
  __int16 *v8; // esi
  int v9; // eax
  __int16 *v10; // ecx
  __int16 v11; // si

  v3 = (_WORD *)dword_10065CB8;
  result = a2 - a3;
  if ( a1 != 0 && dword_10065CB8 != 0 && result >= 0 )
  {
    if ( dword_10035788 == 2 )
    {
      v5 = (__int16 *)(a1 + 4 * a3);
      if ( result > 0 )
      {
        v6 = a2 - a3;
        do
        {
          v7 = *v5;
          v8 = v5 + 1;
          if ( v7 < 0 )
            v7 = -v7;
          v9 = *v8;
          v5 = v8 + 1;
          if ( v9 < 0 )
            v9 = -v9;
          result = (v7 + v9) >> 1;
          if ( result <= 0x7FFF )
          {
            if ( result >= -32768 )
              *v3 = result;
            else
              *v3 = 0x8000;
          }
          else
          {
            *v3 = 0x7FFF;
          }
          ++v3;
          --v6;
        }
        while ( v6 != 0 );
      }
    }
    else
    {
      v10 = (__int16 *)(a1 + 2 * a3);
      if ( result > 0 )
      {
        do
        {
          v11 = *v10++;
          *v3++ = v11;
          --result;
        }
        while ( result != 0 );
      }
    }
  }
  return result;
}

// ---- 1000d9c0 sub_1000D9C0
int __cdecl sub_1000D9C0(int a1, int a2, int a3, char a4)
{
  if ( a3 < 1 || a3 > 2 )
    return -3;
  dword_100357A0 = a1;
  dword_100357A8 = 0;
  dword_1003579C = a2;
  dword_100357B0 = 0;
  dword_10035798 = a3;
  byte_100357A4 = a4;
  byte_100357AC = 0;
  if ( dword_10065CB8 == 0 )
  {
    dword_10065CB8 = sub_100059E0(16128);
    if ( dword_10065CB8 == 0 )
      return -1;
    byte_100357AC = 1;
  }
  sub_10011200(7 << (a3 - 1), (__int64)((double)dword_100201F4 * 0.01 * (double)(a2 << a3) * 0.0625));
  return 1;
}

// ---- 1000da90 sub_1000DA90
_BYTE sub_1000DA90()
{
  _BYTE result; // al

  sub_1000DEB0();
  sub_10011300();
  result = byte_100357AC;
  if ( byte_100357AC != 0 )
  {
    result = (_BYTE)sub_10005A20(dword_10065CB8);
    dword_10065CB8 = 0;
  }
  return result;
}

// ---- 1000dac0 sub_1000DAC0
int __cdecl sub_1000DAC0(int a1, int a2, int a3)
{
  return sub_10011370(7 * a3 + a1 - 7, a2);
}

// ---- 1000daf0 sub_1000DAF0
int __cdecl sub_1000DAF0(int a1)
{
  int result; // eax

  if ( dword_100357B0 == 0 )
  {
    dword_100357B0 = sub_10005A00(7 << (dword_10035798 - 1), 4);
    if ( dword_100357B0 == 0 )
      return -1;
  }
  result = sub_1000DB90(a1);
  if ( result >= 0 && dword_10035798 != 1 )
  {
    dword_10035798 = 3;
    result = sub_1000DB90(a1);
    dword_10035798 = 2;
  }
  return result;
}

// ---- 1000db90 sub_1000DB90
int __cdecl sub_1000DB90(int a1)
{
  char frame_[8] __attribute__((aligned(8)));
#define v9 (*(int *)(frame_ + 0))
#define v10 (*(int *)(frame_ + 4))
  char *v1; // ebp
  int v2; // ebx
  int v3; // esi
  int v4; // edi
  int v5; // esi
  int v6; // edi
  int v7; // ebx
  int result; // eax



  v10 = 0;
  v9 = 0;
  v1 = (char *)sub_1000E300(6);
  sub_10011880(16 * a1);
  if ( v1 != nullptr )
  {
    do
    {
      if ( dword_10035798 == 3 )
        v2 = *((int *)v1 + 3);
      else
        v2 = *((int *)v1 + 2);
      v3 = *v1 - 1;
      if ( dword_10035798 == 3 )
        v3 += 7;
      if ( v2 != 0 )
      {
        if ( byte_100357A4 == 1 && *v1 == 7 )
        {
          v4 = sub_100059E0(2 * *((int *)v1 + 1));
          v9 = v4;
          if ( v4 == 0 )
            return -1;
          sub_1000DFB0(v2, v4, *((int *)v1 + 1));
          v2 = v4;
        }
        if ( *(int *)(dword_100357B0 + 4 * v3) == 0 )
        {
          *(int *)(dword_100357B0 + 4 * v3) = sub_100059E0(128);
          if ( *(int *)(dword_100357B0 + 4 * v3) == 0 )
            return -1;
          sub_1000DD20(v3, *v1 - 1);
        }
        v5 = *(int *)(dword_100357B0 + 4 * v3);
        v6 = sub_10010450(*v1 - 1, *(int *)(v5 + 20));
        v7 = sub_1000E030(v2, v5, a1 >> (*v1 - 1));
        if ( v6 != 0 )
        {
          while ( *(int *)(v6 + 8) < a1 )
          {
            result = sub_1000DF10(v5, v6);
            if ( result < 0 )
              return result;
            result = sub_100113B0(v7, *(int *)(v5 + 124), v5);
            v10 = result;
            if ( result < 0 )
              return result;
            v6 = *(int *)(v6 + 16);
            if ( v6 == 0 )
              break;
          }
        }
      }
      else
      {
        *(int *)(dword_100357B0 + 4 * v3) = 0;
      }
      v1 = ((char *)(uintptr_t)((unsigned *)(v1))[4]);
    }
    while ( v1 != nullptr );
    if ( v9 != 0 )
      sub_10005A20(v9);
  }
  return v10;
}
#undef v9
#undef v10


// ---- 1000dd20 sub_1000DD20
int __cdecl sub_1000DD20(int a1, int a2)
{
  int result; // eax
  _DWORD *v3; // esi
  unsigned int v4; // ebx
  int v5; // ebx
  signed int v6; // edx
  int v7; // eax
  int v8; // ebx
  int v9; // ecx
  int v10; // [esp+Ch] [ebp+4h]

  result = dword_100357B0;
  v3 = ((_DWORD *)(uintptr_t)*(unsigned *)(dword_100357B0 + 4 * a1));
  if ( v3 != nullptr )
  {
    v3[1] = a1;
    *v3 = a2 + 1;
    v3[4] = a2 >= 4;
    v3[15] = (&dword_1001D514)[a2];
    if ( a2 != 0 )
      v10 = 16 * (8 << a2);
    else
      v10 = 256;
    v3[18] = v10;
    v4 = 0x80000 >> a2 >> 15;
    if ( v4 < 2 )
      v4 = 2;
    v5 = 16 * (v4 << a2);
    v3[19] = v5;
    v6 = 16 * dword_100357A0 / 0x3E8u;
    if ( v6 < v5 )
      v6 = v5;
    v7 = v10;
    v3[20] = v6;
    if ( v10 <= v6 )
      v7 = 2 * v6;
    v3[21] = v7;
    v8 = v5 >> 4;
    v3[7] = sub_1000DE50((&dword_1001D530)[a2], (&dword_1001D530)[a2], v8);
    result = sub_1000DE50((&dword_1001D54C)[a2], (&dword_1001D530)[a2], v8);
    v9 = v3[7];
    v3[8] = result;
    v3[5] = 0;
    v3[22] = 0;
    v3[23] = 0;
    v3[24] = 0;
    v3[6] = 0;
    v3[14] = 0;
    v3[27] = 0;
    v3[16] = 0;
    v3[2] = 0;
    v3[11] = v9;
    v3[12] = result;
    v3[9] = v9;
    v3[10] = result;
    v3[13] = 0;
    v3[25] = 0;
    v3[26] = 0;
    v3[28] = 0;
    v3[29] = 0;
    v3[17] = 0;
    v3[30] = 0;
    v3[3] = 0;
    v3[31] = 0;
  }
  return result;
}

// ---- 1000de50 sub_1000DE50
int __cdecl sub_1000DE50(int a1, int a2, int a3)
{
  int v3; // eax

  if ( a2 * ((dword_100357A0 << 15) / 0xAC44u) >= a3 << 15 )
    v3 = (a1 * ((dword_100357A0 << 15) / 0xAC44u)) >> 15;
  else
    v3 = a3 * a1 / a2;
  if ( v3 > dword_1003579C )
    v3 = dword_1003579C;
  return 16 * v3;
}

// ---- 1000deb0 sub_1000DEB0
int (__cdecl *sub_1000DEB0())(int)
{
  int v0; // ecx
  int v1; // edi
  int i; // esi
  int (__cdecl *result)(int); // eax

  v0 = dword_100357B0;
  v1 = 7;
  if ( dword_100357B0 != 0 )
  {
    if ( dword_10035798 != 1 )
      v1 = 14;
    for ( i = 0; i < v1; ++i )
    {
      if ( *(int *)(v0 + 4 * i) != 0 )
      {
        sub_10005A20(*(int *)(v0 + 4 * i));
        v0 = dword_100357B0;
      }
    }
    result = sub_10005A20(v0);
    dword_100357B0 = 0;
  }
  return result;
}

// ---- 1000df10 sub_1000DF10
int __cdecl sub_1000DF10(int a1, int *a2)
{
  int v2; // ecx
  int v3; // eax
  int v4; // esi
  int v5; // ecx
  int v6; // edx

  if ( a1 == 0 || a2 == nullptr )
    return -2;
  v2 = a2[4];
  v3 = a2[2];
  if ( v2 != 0 )
    v4 = *(int *)(v2 + 4);
  else
    v4 = dword_1003579C;
  if ( v4 - v3 < 2426 )
  {
    v3 -= 441;
    v5 = v4 - v3;
    if ( v4 - v3 < 441 )
    {
      v6 = a2[1];
      while ( 1 )
      {
        v3 -= 220;
        v5 += 220;
        if ( v3 - v6 < 220 )
          break;
        if ( v5 >= 441 )
          goto LABEL_13;
      }
      v3 = v6 + 220;
    }
LABEL_13:
    if ( v4 <= v3 )
      return -5;
  }
  *(int *)(a1 + 92) = 16 * v3;
  *(int *)(a1 + 96) = 16 * v4;
  return 1;
}

// ---- 1000e030 sub_1000E030
__int16 *__cdecl sub_1000E030(__int16 *a1, int a2, int a3)
{
  __int16 *result; // eax
  _WORD *v4; // edx
  int v5; // ebp
  int v6; // ecx
  int v7; // edi
  int v8; // ebx
  int v9; // esi
  int v10; // esi
  int v11; // esi
  int i; // ecx
  __int16 v13; // bx

  result = a1;
  v4 = (_WORD *)dword_10065CB8;
  v5 = 1;
  if ( a1 == nullptr || dword_10065CB8 == 0 || a2 == 0 )
    return nullptr;
  if ( dword_10035798 != 1 )
    v5 = 2;
  v6 = *(int *)(a2 + 124);
  if ( v6 != 0 )
  {
    if ( dword_10035798 == 1 )
      return result;
    v10 = *(int *)(v6 + 8);
    if ( v10 != 0 )
      v11 = *(int *)(v10 + 4);
    else
      v11 = *(int *)(v6 + 4);
    v9 = ((v11 - *(int *)(a2 + 72)) >> (*(_BYTE *)a2 + 3)) - 6;
    if ( v9 < 0 )
      v9 = 0;
    v8 = a3 - v9;
    result = &a1[v9 << (v5 - 1)];
  }
  else
  {
    v7 = dword_10065CB8;
    v8 = a3;
    v9 = -6;
    v4 = (_WORD *)(dword_10065CB8 + 12);
    *(int *)dword_10065CB8 = 0;
    *(int *)(v7 + 4) = 0;
    *(int *)(v7 + 8) = 0;
  }
  if ( v8 > 0 )
  {
    for ( i = v8; i != 0; --i )
    {
      v13 = *result;
      result += v5;
      *v4++ = v13;
    }
  }
  return (__int16 *)(dword_10065CB8 - 2 * v9);
}

// ---- 1000e100 OctConstruct
int __cdecl OctConstruct(int a1, int a2, int a3)
{
  int v4; // eax
  int v5; // esi
  int v6; // edi
  int v7; // eax
  int v8; // eax
  int v9; // [esp-4h] [ebp-10h]

  if ( a1 == 0 )
    return -2;
  if ( a2 <= 0 )
    return -3;
  if ( a3 < 1 || a3 > 2 )
    return -4;
  dword_100357E0 = a1;
  dword_100357BC = a3;
  dword_100357DC = a2;
  dword_100357B4 = 0;
  dword_100357D8 = (__int64)81.0;
  dword_100357D0 = (__int64)41.0;
  dword_100357CC = (__int64)41.0;
  dword_100357D4 = (__int64)10.0;
  dword_100357C0 = 0;
  v4 = sub_100059E0(24);
  dword_100357F0 = v4;
  if ( v4 != 0 )
  {
    sub_1000E410(v4, 1, 0, 0);
    v5 = dword_100357F0;
    v6 = 1;
    while ( 1 )
    {
      v7 = sub_100059E0(24);
      *(int *)(v5 + 20) = v7;
      if ( v7 == 0 )
        break;
      ++v6;
      v9 = v5;
      v5 = v7;
      sub_1000E410(v7, v6, 0, v9);
      if ( v6 >= 7 )
      {
        v8 = dword_100357DC;
        dword_100357C4 = 0;
        dword_100357C8 = 0;
        dword_100357E8 = 0;
        dword_100357EC = 0;
        dword_100357E4 = 0;
        dword_100357B8 = dword_100357DC;
        if ( (dword_100357DC & 0x3F) != 0 )
        {
          LOBYTE(v8) = dword_100357DC & 0xC0;
          dword_100357B8 = v8 + 64;
        }
        return 1;
      }
    }
  }
  return -1;
}

// ---- 1000e240 OctDestruct
int (__cdecl *OctDestruct())(int)
{
  int v0; // eax
  int v1; // esi
  int (__cdecl *result)(int); // eax

  v0 = dword_100357F0;
  if ( dword_100357F0 != 0 )
  {
    do
    {
      v1 = *(int *)(v0 + 20);
      sub_10005A20(v0);
      v0 = v1;
    }
    while ( v1 != 0 );
  }
  dword_100357F0 = 0;
  sub_1000E290();
  result = (int (__cdecl *)(int))dword_100357E4;
  if ( dword_100357E4 != 0 )
  {
    result = sub_10005A20(dword_10065CB8);
    dword_10065CB8 = 0;
  }
  return result;
}

// ---- 1000e290 sub_1000E290
int (__cdecl *sub_1000E290())(int)
{
  int (__cdecl *result)(int); // eax

  if ( dword_100357C8 != 0 )
  {
    sub_10005A20(dword_100357C8);
    dword_100357C8 = 0;
  }
  if ( dword_100357EC != 0 )
  {
    sub_10005A20(dword_100357EC);
    dword_100357EC = 0;
  }
  if ( dword_100357E8 != 0 )
  {
    sub_10005A20(dword_100357E8);
    dword_100357E8 = 0;
  }
  result = (int (__cdecl *)(int))dword_100357C0;
  if ( dword_100357C0 != 0 )
  {
    result = sub_10005A20(dword_100357C0);
    dword_100357C0 = 0;
  }
  dword_100357C4 = 0;
  return result;
}

// ---- 1000e300 sub_1000E300
int __cdecl sub_1000E300(int a1)
{
  int result; // eax
  int i; // ecx

  result = dword_100357F0;
  for ( i = 0; result != 0; ++i )
  {
    if ( i >= a1 )
      break;
    result = *(int *)(result + 20);
  }
  return result;
}

// ---- 1000e320 OctGetTotalSamples
int OctGetTotalSamples()
{
  int v0; // ecx
  int result; // eax
  int v2; // edx

  v0 = dword_100357F0;
  for ( result = 0; v0 != 0; v0 = *(int *)(v0 + 20) )
  {
    v2 = *(int *)(v0 + 4);
    if ( v2 != 0 )
      result += v2 + 256;
  }
  if ( dword_100357BC != 1 )
    result *= 2;
  return result;
}

// ---- 1000e350 sub_1000E350
int __cdecl sub_1000E350(signed int a1)
{
  signed int v1; // ecx
  int result; // eax
  int v3; // edx
  int v4; // ecx

  v1 = a1;
  if ( (a1 & 0x3F) != 0 )
    v1 = (a1 & 0xFFFFFFC0) + 64;
  result = v1 + 256;
  v3 = 5;
  v4 = v1 >> 1;
  do
  {
    v4 >>= 1;
    --v3;
    result += v4 + 256;
  }
  while ( v3 != 0 );
  return result;
}

// ---- 1000e380 OctGetBandAdrs
int __cdecl OctGetBandAdrs(int a1, int a2)
{
  int *v2; // eax
  int v3; // ecx

  v2 = (int *)dword_100357F0;
  v3 = 0;
  if ( dword_100357F0 == 0 )
    return 0;
  while ( v3 < a1 )
  {
    v2 = (int *)v2[5];
    ++v3;
    if ( v2 == nullptr )
      return 0;
  }
  if ( a2 != 0 )
  {
    if ( a2 == 1 )
      return v2[3];
    return 0;
  }
  return v2[2];
}

// ---- 1000e3c0 OctDivide
int __cdecl OctDivide(unsigned int a1)
{
  unsigned int v1; // ebx
  int result; // eax

  v1 = a1;
  if ( (a1 & 0x3F) != 0 )
    v1 = (a1 & 0xFFFFFFC0) + 64;
  result = sub_1000E440(v1);
  if ( result >= 0 )
  {
    if ( dword_100357BC != 1 )
    {
      dword_100357BC = 3;
      result = sub_1000E440(v1);
      if ( result < 0 )
        return result;
      dword_100357BC = 2;
    }
    return 1;
  }
  return result;
}

// ---- 1000e410 sub_1000E410
int __cdecl sub_1000E410(int a1, char a2, int a3, int a4)
{
  *(_BYTE *)a1 = a2;
  *(int *)(a1 + 4) = a3;
  *(int *)(a1 + 8) = 0;
  *(int *)(a1 + 12) = 0;
  *(int *)(a1 + 16) = a4;
  *(int *)(a1 + 20) = 0;
  return a1;
}

// ---- 1000e440 sub_1000E440
int __cdecl sub_1000E440(int a1)
{
  char frame_[144] __attribute__((aligned(8)));
#define v58 (*(int *)(frame_ + 0))
#define v59 (*(int *)(frame_ + 28))
#define v60 (*(int *)(frame_ + 32))
#define v61 (*(int *)(frame_ + 36))
#define v62 (*(unsigned int *)(frame_ + 40))
#define v63 (*(int *)(frame_ + 44))
#define v64 (*(int *)(frame_ + 48))
#define v66 (*(int *)(frame_ + 56))
#define v68 (*(int *)(frame_ + 64))
#define v69 (*(int *)(frame_ + 68))
#define v70 (*(int *)(frame_ + 72))
#define v71 (*(unsigned int *)(frame_ + 76))
#define v72 (*(char *)(frame_ + 80))
#define v73 (*(int *)(frame_ + 84))
#define v75 (*(int *)(frame_ + 92))
#define v76 (*(char *)(frame_ + 96))
#define v77 (*(unsigned int *)(frame_ + 100))
#define v78 ((double *)(frame_ + 112))
  int v1; // ecx
  _DWORD *v2; // ebx
  int v3; // esi
  int v4; // edi
  int result; // eax
  char *v6; // esi
  int v7; // edi
  _DWORD *v8; // eax
  char *v9; // edx
  int v10; // edx
  int i; // eax
  char v12; // bl
  _WORD *v13; // eax
  int j; // ecx
  _WORD *v15; // esi
  int v16; // ebx
  int v17; // eax
  _WORD *v18; // edi
  double v19; // st7
  __int16 *v20; // edi
  __int16 *v21; // ebx
  unsigned int v22; // ecx
  __int16 *v23; // edi
  _WORD *v24; // esi
  unsigned int v25; // ecx
  __int16 v26; // ax
  double v27; // st7
  _WORD *v28; // esi
  unsigned int v29; // ecx
  _WORD *v30; // esi
  unsigned int v31; // ecx
  unsigned int v32; // edi
  __int16 *v33; // edi
  _WORD *v34; // esi
  unsigned int v35; // ecx
  __int64 v36; // rax
  int v37; // eax
  __int16 v38; // dx
  _WORD *v39; // ecx
  __int16 *v40; // eax
  int k; // edx
  __int16 v42; // bx
  _WORD *v43; // ecx
  int v44; // edx
  __int16 *v45; // eax
  __int16 v46; // bx
  __int16 *v47; // eax
  int v48; // ecx
  __int16 v49; // di
  int v50; // ecx
  __int16 v51; // di
  _WORD *v52; // ecx
  int v53; // edx
  __int16 *v54; // eax
  __int16 v55; // di
  int v56; // esi
  __int16 *v57; // [esp-1Ch] [ebp-9Ch]







  _DWORD *v65; // [esp+24h] [ebp-5Ch]

  void *v67; // [esp+2Ch] [ebp-54h]






  void *v74; // [esp+48h] [ebp-38h]





  v68 = dword_100357BC != 1;
  v1 = *(_DWORD *)(dword_100357F0 + 4);
  v2 = (_DWORD *)(dword_100357F0 + 4);
  v59 = v68 + 1;
  v3 = dword_100357D8;
  v61 = 4;
  v72 = 2;
  v63 = dword_100357F0;
  v73 = dword_100357D8;
  v60 = dword_100357D0;
  if ( v1 != 0 )
    v62 = 0;
  else
    v62 = dword_100357D8 & 0xFFFFFFFE;
  v70 = v1 + a1 < dword_100357DC ? 0 : dword_100357D0;
  v4 = sub_1000EC10(a1, *(char *)dword_100357F0, 4, v62);
  v69 = v4;
  result = sub_1000EAD0(v4 + (v3 & 1));
  if ( result >= 0 )
  {
    v74 = &unk_1001D588;
    v67 = &unk_1001D988;
    v77 = v4 - v62;
    if ( v62 != 0 )
    {
      dword_100357B4 = a1;
      v64 = dword_10065CB8 + 2 * (2 * v3 - v62);
      v66 = dword_100357C8 + 2 * (v3 + v60 - v62);
    }
    else
    {
      v64 = dword_10065CB8 + 2 * v3;
      v66 = dword_100357C8 + 2 * v60;
    }
    result = sub_1000ECD0(v4, *v2);
    if ( result >= 0 )
    {
      v6 = (char *)v63;
      if ( v63 != 0 )
      {
        while ( 1 )
        {
          v7 = *v6;
          v76 = *v6;
          if ( v7 != 1 )
          {
            if ( v7 == 2 )
            {
              v9 = ((char *)(uintptr_t)((unsigned *)(v6))[5]);
              goto LABEL_71;
            }
            v69 = sub_1000EC10(a1, v7, v61, v62);
          }
          if ( dword_100357BC == 3 )
          {
            v8 = v6 + 12;
            v65 = v6 + 12;
          }
          else
          {
            v8 = v6 + 8;
            v65 = v6 + 8;
          }
          if ( *v8 != 0 )
          {
            v12 = v68;
          }
          else
          {
            v10 = 0;
            if ( dword_100357BC == 3 )
            {
              *v8 = *((_DWORD *)v6 + 2) + 2;
            }
            else
            {
              for ( i = 2; i < v7; ++i )
              {
                if ( v7 - i == 1 )
                  i = v7;
                v10 += ((dword_100357B8 >> (v7 - i)) + 256) << v68;
              }
              *v65 = dword_100357E0 + 2 * v10;
            }
            sub_1000EC70(v7, v61);
            v12 = v68;
            v13 = (_WORD *)(*v65 + 2 * (dword_100357B8 >> (v7 - 1) << v68));
            for ( j = 256; j != 0; --j )
            {
              *v13 = 0;
              v13 += v59;
            }
            v8 = v65;
          }
          v15 = (_WORD *)(*v8 + 2 * (*((_DWORD *)v6 + 1) << v12));
          if ( v7 == 7 )
          {
            v47 = (__int16 *)(v64 + 2 * v62);
            v48 = a1;
            if ( a1 > 0 )
            {
              do
              {
                v49 = *v47++;
                *v15 = v49;
                v15 += v59;
                --v48;
              }
              while ( v48 != 0 );
            }
            v50 = v70;
            if ( v70 > 0 )
            {
              do
              {
                v51 = *v47++;
                *v15 = v51;
                v15 += v59;
                --v50;
              }
              while ( v50 != 0 );
            }
            if ( v62 != 0 )
            {
              v52 = (_WORD *)(*v65 + 2 * ((128 << v12) + (dword_100357B8 >> 6 << v12)));
              v53 = v60;
              v54 = (__int16 *)(v64 + 2 * v62 - 2);
              if ( v60 > 0 )
              {
                do
                {
                  v55 = *v54--;
                  *v52 = v55;
                  v52 += v59;
                  --v53;
                }
                while ( v53 != 0 );
              }
            }
            goto LABEL_68;
          }
          v16 = sub_1000EDE0(v64, v66, v63, v61);
          if ( v16 < v69 )
          {
            v17 = v64 - v66;
            v18 = (_WORD *)(v66 + 2 * v16);
            while ( 1 )
            {
              v19 = sub_1000EF00((char *)v18 + v17, v74, v73);
              *v18 = sub_1000F3C0((__int64)v19);
              v16 += v61;
              v18 += v61;
              if ( v16 >= v69 )
                break;
              v17 = v64 - v66;
            }
          }
          v20 = (__int16 *)(v64 + 2 * v62);
          v21 = (__int16 *)(v66 + 2 * v62);
          if ( v61 == 4 )
          {
            if ( a1 > 0 )
            {
              v71 = (unsigned int)(a1 + 3) >> 2;
              do
              {
                sub_1000F030(v21, v67, v60, v78);
                v22 = *v20 - (unsigned int)(__int64)(v78[0] * 4.0);
                v23 = v20 + 1;
                *v15 = sub_1000F3C0(v22);
                v24 = &v15[v59];
                v25 = *v23++ - (unsigned int)(__int64)(v78[1] * 4.0);
                v26 = sub_1000F3C0(v25);
                v27 = v78[2] * 4.0;
                *v24 = v26;
                v28 = &v24[v59];
                v29 = *v23++ - (unsigned int)(__int64)v27;
                *v28 = sub_1000F3C0(v29);
                v30 = &v28[v59];
                v31 = *v23 - (unsigned int)(__int64)(v78[3] * 4.0);
                v20 = v23 + 1;
                *v30 = sub_1000F3C0(v31);
                v21 += 4;
                v15 = &v30[v59];
                --v71;
              }
              while ( v71 != 0 );
            }
            v32 = v62;
            v73 = dword_100357CC;
            v60 = dword_100357D4;
            v74 = &unk_1001D828;
            v67 = &unk_1001DAE8;
          }
          else
          {
            if ( a1 >> 1 > 0 )
            {
              v75 = a1 >> 1;
              do
              {
                sub_1000F370(v21, v67, v60);
                v58 = *v20 - *v21;
                v33 = v20 + 1;
                *v15 = sub_1000F3C0(v58);
                v34 = &v15[v59];
                v57 = v21 + 1;
                v21 += 2;
                v35 = *v33 - (unsigned int)(__int64)(sub_1000F370(v57, v67, v60) * (double)v61);
                v20 = v33 + 1;
                *v34 = sub_1000F3C0(v35);
                v15 = &v34[v59];
                --v75;
              }
              while ( v75 != 0 );
            }
            if ( (a1 & 1) != 0 )
            {
              v36 = (__int64)(sub_1000F370(v21, v67, v60) * (double)v61);
              *v15 = sub_1000F3C0(*v20 - (_DWORD)v36);
            }
            v37 = v70;
            if ( v70 != 0 )
            {
              if ( v70 > 0 )
              {
                do
                {
                  v38 = *v20++;
                  *v15 = v38;
                  v15 += v59;
                  --v37;
                }
                while ( v37 != 0 );
              }
              v70 = v60;
            }
            v32 = v62;
            if ( v62 == 0 )
              goto LABEL_56;
            v39 = (_WORD *)(*v65 + 2 * ((128 << v68) + (dword_100357B8 >> (v76 - 1) << v68)));
            v40 = (__int16 *)(v64 + 2 * v62 - 2);
            if ( v60 > 0 )
            {
              for ( k = v60; k != 0; --k )
              {
                v42 = *v40--;
                *v39 = v42;
                v39 += v59;
              }
            }
          }
          if ( v32 != 0 )
          {
            v43 = (_WORD *)(v64 + 2 * (v32 - (dword_100357D8 >> v72)));
            goto LABEL_57;
          }
LABEL_56:
          v43 = (_WORD *)v64;
LABEL_57:
          v44 = 0;
          if ( v69 > 0 )
          {
            v45 = (__int16 *)v66;
            do
            {
              v46 = *v45;
              v45 += v61;
              *v43 = v46;
              v44 += v61;
              ++v43;
            }
            while ( v44 < v69 );
          }
LABEL_68:
          if ( dword_100357BC != 2 )
            *(_DWORD *)(v63 + 4) += a1;
          v56 = a1 >> v72;
          v61 = 2;
          v9 = ((char *)(uintptr_t)*(unsigned *)(v63 + 20));
          v72 = 1;
          a1 = v56;
LABEL_71:
          v63 = (int)v9;
          if ( v9 == nullptr )
            break;
          v6 = v9;
        }
      }
      sub_100102F0(dword_100357C4, v66 + 2 * v62, v77);
      return 1;
    }
  }
  return result;
}
#undef v58
#undef v59
#undef v60
#undef v61
#undef v62
#undef v63
#undef v64
#undef v66
#undef v68
#undef v69
#undef v70
#undef v71
#undef v72
#undef v73
#undef v75
#undef v76
#undef v77
#undef v78


// ---- 1000ead0 sub_1000EAD0
int __cdecl sub_1000EAD0(int a1)
{
  int v1; // esi
  int v2; // eax
  int v3; // eax
  int v5; // esi
  int v6; // eax

  v1 = sub_1000EEC0(1, 0);
  v2 = sub_1000EEC0(7, 0);
  if ( v1 <= v2 )
    v3 = a1 + 2 * v2;
  else
    v3 = a1 + 2 * v1;
  if ( dword_10065CB8 != 0 )
  {
    sub_10010340(dword_10065CB8, v3);
  }
  else
  {
    if ( v3 < 8064 )
      v3 = 8064;
    dword_10065CB8 = sub_10005A00(v3, 2);
    if ( dword_10065CB8 == 0 )
      return -1;
    dword_100357E4 = 1;
  }
  v5 = sub_1000EEC0(1, 1);
  v6 = sub_1000EEC0(7, 1);
  if ( v5 > v6 )
    v6 = v5;
  if ( dword_100357C8 != 0 )
  {
    sub_10010340(dword_100357C8, a1 + v6);
  }
  else
  {
    dword_100357C8 = sub_10005A00(a1 + v6, 2);
    if ( dword_100357C8 == 0 )
      return -1;
  }
  if ( dword_100357EC == 0 )
  {
    dword_100357EC = sub_100059E0(2 * a1);
    if ( dword_100357EC == 0 )
      return -1;
  }
  if ( dword_100357BC == 3 && dword_100357E8 == 0 )
  {
    dword_100357E8 = sub_100059E0(2 * a1);
    if ( dword_100357E8 == 0 )
      return -1;
  }
  if ( dword_100357C0 != 0 )
    return 1;
  dword_100357C0 = sub_10005A00(7, 4);
  if ( dword_100357C0 != 0 )
    return 1;
  return -1;
}

// ---- 1000ec10 sub_1000EC10
int __cdecl sub_1000EC10(int a1, int a2, int a3, int a4)
{
  int v4; // esi
  int i; // ecx

  v4 = 0;
  for ( i = 0; i < 7 - (a3 >> 1) - a2; ++i )
    v4 += (dword_100357CC + 2 * dword_100357D4) << i;
  return a4 + sub_1000EEC0(a2, 1) + a1 + a3 * v4;
}

// ---- 1000ec70 sub_1000EC70
int __cdecl sub_1000EC70(int a1, int a2)
{
  int v2; // esi
  int v3; // ebx
  int result; // eax
  int v5; // edx
  int i; // ecx

  v2 = 0;
  v3 = dword_100357CC + 2 * dword_100357D4;
  result = sub_1000EEC0(a1, 1);
  v5 = 7 - (a2 >> 1) - a1;
  for ( i = 0; i < v5; ++i )
    v2 += v3 << i;
  *(int *)(dword_100357C0 + 4 * a1 - 4) = result + a2 * v2;
  return result;
}

// ---- 1000ecd0 sub_1000ECD0
int __cdecl sub_1000ECD0(int a1, int a2)
{
  _WORD *v2; // edx
  int v4; // edi
  __int16 *v5; // eax
  __int16 v6; // cx

  v2 = (_WORD *)dword_10065CB8;
  if ( dword_10065CB8 == 0 )
    return -2;
  if ( a2 != 0 )
  {
    v4 = a1 + 2 * dword_100357D8;
    if ( dword_100357BC == 1 )
      v5 = (__int16 *)(dword_100357E0 + 2 * (a2 - dword_100357D8));
    else
      v5 = (__int16 *)(dword_100357E0 + 4 * (a2 - dword_100357D8));
    if ( a2 + dword_100357D8 + a1 >= dword_100357DC )
      v4 = dword_100357D8 + dword_100357DC - a2;
  }
  else
  {
    v4 = a1;
    v2 = (_WORD *)(dword_10065CB8 + 4 * dword_100357D8);
    v5 = (__int16 *)dword_100357E0;
    if ( a1 >= dword_100357DC )
      v4 = dword_100357DC;
  }
  if ( dword_100357BC == 1 )
  {
    dword_100357C4 = dword_100357EC;
    sub_100102F0(v2, v5, v4);
    return dword_100357C4 != 0 ? 1 : -2;
  }
  else
  {
    if ( dword_100357BC == 2 )
    {
      dword_100357C4 = dword_100357EC;
    }
    else
    {
      ++v5;
      dword_100357C4 = dword_100357E8;
    }
    if ( v4 > 0 )
    {
      do
      {
        v6 = *v5;
        v5 += 2;
        *v2++ = v6;
        --v4;
      }
      while ( v4 != 0 );
    }
    return dword_100357C4 != 0 ? 1 : -2;
  }
}

// ---- 1000ede0 sub_1000EDE0
int __cdecl sub_1000EDE0(int a1, int a2, char *a3, int a4)
{
  char *v4; // ebp
  int v6; // edi
  int v7; // esi
  int v8; // eax
  int v9; // edi
  _WORD *v10; // edx
  _WORD *v11; // ecx
  int v12; // esi
  int v13; // edx
  char *v14; // edi
  unsigned int v15; // ecx
  char *v16; // edi
  int i; // ecx

  v4 = a3;
  if ( *((_DWORD *)a3 + 1) == 0 )
    return 0;
  v6 = *a3;
  v7 = sub_1000EEC0(v6, 0);
  v8 = sub_1000EEC0(v6, 1);
  v9 = dword_100357B4 >> (v6 - 1);
  if ( *a3 != 1 )
  {
    v10 = (_WORD *)(a1 - 2 * v7);
    v11 = (_WORD *)(dword_100357C4 + 2 * ((v9 - v7) << (a4 >> 1)));
    if ( v7 > 0 )
    {
      do
      {
        *v10++ = *v11;
        v11 += a4;
        --v7;
      }
      while ( v7 != 0 );
    }
    v4 = a3;
  }
  v12 = *(_DWORD *)(dword_100357C0 + 4 * *v4 - 4);
  sub_100102F0(a2 - 2 * v8, dword_100357C4 + 2 * (v9 - v8), v12 + v8);
  v13 = v12;
  if ( (v12 & (a4 - 1)) != 0 )
  {
    v12 += a4 - (v12 & (a4 - 1));
    if ( v13 < v12 )
    {
      v14 = (char *)(a2 + 2 * v13);
      v15 = (unsigned int)(v12 - v13) >> 1;
      memset(v14, 0, 4 * v15);
      v16 = &v14[4 * v15];
      for ( i = ((_BYTE)v12 - (_BYTE)v13) & 1; i != 0; --i )
      {
        *(_WORD *)v16 = 0;
        v16 += 2;
      }
    }
  }
  return v12;
}

// ---- 1000eec0 sub_1000EEC0
int __cdecl sub_1000EEC0(int a1, int a2)
{
  if ( a1 == 1 )
  {
    if ( a2 == 0 )
      return dword_100357D8;
    if ( a2 == 1 )
      return dword_100357D0;
    return 0;
  }
  if ( a2 == 0 )
    return dword_100357CC;
  if ( a2 != 1 )
    return 0;
  return 2 * dword_100357D4;
}

// ---- 1000ef00 sub_1000EF00
double __cdecl sub_1000EF00(__int16 *a1, double *a2, int a3)
{
  __int16 *v3; // edx
  __int16 *v4; // ecx
  double *v5; // eax
  int v6; // esi
  double result; // st7
  int v8; // edi
  __int16 *v9; // ecx
  int v10; // ebx
  __int16 *v11; // edx
  double v12; // st6
  int v13; // edi
  int v14; // ebx
  double v15; // st7
  double v16; // st6
  double *v17; // eax
  int v18; // edi
  int v19; // ebx
  double v20; // st7
  double v21; // st6
  int v22; // edi
  int v23; // ebx
  double v24; // st7
  double v25; // st6
  int v26; // edi
  int v27; // ebx
  double v28; // st7
  double v29; // st6
  int v30; // edi
  int v31; // ebx
  double v32; // st7
  double v33; // st6
  int v34; // edi
  double v35; // st7
  double v36; // st6
  int v37; // [esp+Ch] [ebp+4h]

  v3 = a1 + 1;
  v4 = a1 - 1;
  v5 = a2 + 1;
  v6 = a3 >> 3;
  result = (double)*a1 * *a2;
  do
  {
    v8 = *v3 + *v4;
    v9 = v4 - 1;
    v10 = v3[1];
    v11 = v3 + 1;
    v12 = (double)v8;
    v13 = v10 + *v9--;
    v14 = v11[1];
    v15 = result + v12 * *v5;
    ++v11;
    v16 = (double)v13 * v5[1];
    v17 = v5 + 1;
    v18 = v14 + *v9;
    v19 = v11[1];
    v20 = v15 + v16;
    --v9;
    v21 = (double)v18 * v17[1];
    ++v11;
    ++v17;
    v22 = v19 + *v9--;
    v23 = v11[1];
    v24 = v20 + v21;
    ++v11;
    v25 = (double)v22 * v17[1];
    ++v17;
    v26 = v23 + *v9;
    v27 = v11[1];
    v28 = v24 + v25;
    --v9;
    v29 = (double)v26 * v17[1];
    ++v11;
    ++v17;
    v30 = v27 + *v9--;
    v31 = v11[1];
    v32 = v28 + v29;
    ++v11;
    v33 = (double)v30 * v17[1];
    ++v17;
    v34 = v31 + *v9;
    v35 = v32 + v33;
    --v9;
    v36 = (double)v34 * v17[1];
    v37 = v11[1] + *v9;
    v4 = v9 - 1;
    v3 = v11 + 2;
    v5 = v17 + 3;
    --v6;
    result = v35 + v36 + (double)v37 * *(v5 - 1);
  }
  while ( v6 != 0 );
  return result;
}

// ---- 1000f030 sub_1000F030
int __cdecl sub_1000F030(__int16 *a1, double *a2, int a3, int a4)
{
  char frame_[128] __attribute__((aligned(8)));
#define v24 (*(int *)(frame_ + 4))
#define v25 (*(int *)(frame_ + 4))
#define v26 (*(double *)(frame_ + 8))
#define v27 (*(double *)(frame_ + 8))
#define v28 (*(double *)(frame_ + 8))
#define v29 (*(double *)(frame_ + 16))
#define v30 (*(double *)(frame_ + 16))
#define v31 (*(double *)(frame_ + 16))
#define v32 (*(double *)(frame_ + 24))
#define v33 (*(double *)(frame_ + 32))
#define v34 (*(double *)(frame_ + 40))
#define v35 (*(double *)(frame_ + 40))
#define v36 (*(double *)(frame_ + 40))
#define v37 (*(double *)(frame_ + 48))
#define v38 (*(double *)(frame_ + 56))
#define v39 (*(double *)(frame_ + 64))
#define v40 (*(double *)(frame_ + 72))
#define v41 (*(double *)(frame_ + 80))
#define v42 (*(double *)(frame_ + 88))
#define v43 (*(double *)(frame_ + 96))
#define v44 (*(double *)(frame_ + 104))
#define v45 (*(double *)(frame_ + 112))
#define v46 (*(double *)(frame_ + 120))
  double v4; // st7
  __int16 *v5; // ecx
  __int16 *v6; // edx
  double v7; // st6
  unsigned int *v8; // eax
  int v9; // esi
  unsigned int v10; // edi
  unsigned int v11; // ebx
  int *v12; // eax
  __int16 *v13; // edx
  int v14; // ebx
  int v15; // edi
  __int16 *v16; // ecx
  double v17; // st5
  double v18; // st5
  int v19; // edi
  int v20; // ebx
  int v21; // ebx
  double v22; // st5
























  v4 = (double)a1[1];
  v38 = (double)a1[2];
  v37 = (double)a1[3];
  v5 = a1 + 5;
  v46 = (double)a1[4];
  v43 = v38;
  v42 = v4;
  v41 = (double)*a1;
  v6 = a1 - 2;
  v40 = (double)*(a1 - 1);
  v32 = a2[1];
  v7 = v41 * *a2;
  v33 = a2[2];
  v8 = (unsigned int *)(a2 + 3);
  v26 = v4 * *a2;
  v9 = a3 >> 2;
  v29 = v38 * *a2;
  v45 = v37 * *a2;
  do
  {
    v10 = *v8;
    v11 = v8[1];
    v12 = v8 + 2;
    v39 = COERCE_DOUBLE(__PAIR64__(v11, v10));
    v13 = v6 - 1;
    LODWORD(v44) = *v12;
    v34 = (v40 + v4) * v32 + v7;
    v4 = (double)*v5;
    v24 = v13[1];
    v14 = v12[1];
    v15 = *v13;
    v12 += 2;
    --v13;
    HIDWORD(v44) = v14;
    v16 = v5 + 2;
    v17 = (v43 + v46) * v32 + v45;
    v43 = (double)v24;
    v27 = (v41 + v38) * v32 + v26 + (v40 + v37) * v33;
    v30 = (v42 + v37) * v32 + v29 + (v41 + v46) * v33;
    v18 = v17 + (v42 + v4) * v33;
    v42 = (double)v15;
    v35 = (v43 + v38) * v33 + v34;
    v38 = (double)*(v16 - 1);
    v25 = *v13;
    v19 = *v16;
    v31 = (v40 + v4) * v39 + v30;
    v20 = v12[1];
    v12 += 2;
    HIDWORD(v32) = v20;
    v21 = v12[1];
    v6 = v13 - 2;
    v5 = v16 + 2;
    v8 = v12 + 2;
    v22 = v18 + (v41 + v38) * v39;
    --v9;
    v41 = (double)v25;
    HIDWORD(v33) = v21;
    v36 = (v42 + v37) * v39 + v35;
    v37 = (double)v19;
    v28 = (v43 + v46) * v39 + v27;
    v45 = (v40 + v37) * v44 + v22;
    LODWORD(v32) = *(v8 - 4);
    v40 = (double)v6[1];
    LODWORD(v33) = *(v8 - 2);
    v7 = (v46 + v41) * v44 + v36;
    v46 = (double)*(v5 - 1);
    v26 = (v42 + v4) * v44 + v28;
    v29 = (v43 + v38) * v44 + v31;
  }
  while ( v9 != 0 );
  *(double *)(a4 + 8) = v26;
  *(int *)(a4 + 16) = LODWORD(v29);
  *(double *)a4 = v7;
  *(int *)(a4 + 20) = HIDWORD(v29);
  *(double *)(a4 + 24) = v45;
  return a4;
}
#undef v24
#undef v25
#undef v26
#undef v27
#undef v28
#undef v29
#undef v30
#undef v31
#undef v32
#undef v33
#undef v34
#undef v35
#undef v36
#undef v37
#undef v38
#undef v39
#undef v40
#undef v41
#undef v42
#undef v43
#undef v44
#undef v45
#undef v46


// ---- 1000f370 sub_1000F370
double __cdecl sub_1000F370(__int16 *a1, int a2, int a3)
{
  __int16 *v4; // eax
  __int16 *v5; // ecx
  double result; // st7
  int v8; // [esp+Ch] [ebp+4h]

  v4 = a1 + 1;
  v5 = a1 - 1;
  result = (double)*a1 * 0.5;
  do
  {
    a2 += 8;
    v8 = *v4 + *v5;
    v4 += 2;
    v5 -= 2;
    --a3;
    result = result + (double)v8 * *(double *)(a2 - 8);
  }
  while ( a3 != 0 );
  return result;
}

// ---- 1000f3c0 sub_1000F3C0
__int16 __cdecl sub_1000F3C0(int a1)
{
  __int16 result; // ax

  result = a1;
  if ( a1 < -32768 )
    return 0x8000;
  if ( a1 > 0x7FFF )
    return 0x7FFF;
  return result;
}

// ---- 1000f3e0 OctReSynth
int __cdecl OctReSynth(int *a1, int a2, int a3)
{
  char frame_[80] __attribute__((aligned(8)));
#define v16 (*(int *)(frame_ + 4))
#define v17 (*(unsigned int *)(frame_ + 8))
#define v18 (*(int *)(frame_ + 12))
#define v19 (*(int *)(frame_ + 16))
#define v20 (*(int *)(frame_ + 20))
#define v22 (*(int *)(frame_ + 28))
#define v23 (*(int *)(frame_ + 36))
#define v24 ((int *)(frame_ + 40))
#define v25 (*(int *)(frame_ + 48))
#define v26 (*(int *)(frame_ + 52))
#define v27 (*(int *)(frame_ + 56))
#define v28 (*(int *)(frame_ + 60))
#define v29 (*(int *)(frame_ + 64))
#define v30 (*(int *)(frame_ + 68))
#define v31 (*(int *)(frame_ + 72))
#define v32 (*(unsigned int *)(frame_ + 76))
  unsigned int v3; // ecx
  int v5; // esi
  int v6; // eax
  unsigned int v7; // edi
  int v8; // ebx
  int v9; // esi
  int v10; // ebp
  int v11; // edi
  int v12; // eax
  int v13; // esi
  int v14; // ebp
  int v15; // eax
















  int i; // [esp+58h] [ebp+Ch]

  v3 = a2;
  if ( (a2 & 0x3F) != 0 )
  {
    v3 = (a2 & 0xFFFFFFC0) + 64;
    a2 = v3;
  }
  dword_100357B8 = v3;
  dword_100357BC = a3;
  if ( *a1 == 0 )
    return -2;
  v5 = sub_1000EEC0(1, 1);
  v6 = sub_1000EEC0(7, 1);
  if ( v5 >= v6 )
  {
    v17 = v5 & 0xFFFFFFFE;
    v7 = v5 & 0xFFFFFFFE;
  }
  else
  {
    LOBYTE(v6) = v6 & 0xFE;
    v7 = v6;
    v17 = v6;
  }
  v8 = 3 * v7 + 4096;
  v9 = sub_100059E0(2 * v8);
  v16 = v9;
  if ( v9 == 0 )
    return -1;
  v20 = sub_100059E0(4 * v8);
  if ( v20 == 0 )
    return -1;
  v10 = sub_100059E0(40 * v7);
  v23 = v10;
  if ( v10 == 0 )
    return -1;
  v31 = a3;
  v26 = v9;
  v27 = v20;
  v28 = v10;
  v29 = v10;
  v30 = a2;
  v32 = v7;
  for ( i = 0; i < dword_100357BC; ++i )
  {
    v11 = 0;
    sub_10010340(v9, v8);
    v12 = a2;
    if ( a2 > 0 )
    {
      v18 = a2;
      v19 = 2 * i;
      while ( 1 )
      {
        v22 = v11 + 4096;
        dword_100357B4 = v11 + 4096 >= v12 ? v18 : 4096;
        sub_10010360(v20, v8);
        v13 = 6;
        v25 = 0;
        v14 = dword_100357B4 >> 6;
        do
        {
          v24[0] = a1[v13];
          if ( v24[0] != 0 )
          {
            v15 = v24[0] + 2 * (i + a3 * (v11 >> v13));
          }
          else
          {
            sub_10010340(v16, v8);
            v15 = v16 + 2 * v17;
          }
          v24[0] = v15;
          if ( v13 == 2 )
          {
            v25 = *a1 + v19;
            v24[1] = v25;
            sub_10010340(v16, v8);
          }
          v14 = sub_1000F680(v11, v13, v24, v14);
          if ( sub_1000F980(v11, v24, v14) == 0 )
            break;
          --v13;
        }
        while ( v13 >= 0 );
        v11 += 4096;
        v18 -= 4096;
        v19 += a3 << 13;
        if ( v22 >= a2 )
          break;
        v12 = a2;
      }
      v9 = v16;
      v10 = v23;
    }
  }
  sub_10005A20(v9);
  sub_10005A20(v20);
  sub_10005A20(v10);
  return 1;
}
#undef v16
#undef v17
#undef v18
#undef v19
#undef v20
#undef v22
#undef v23
#undef v24
#undef v25
#undef v26
#undef v27
#undef v28
#undef v29
#undef v30
#undef v31
#undef v32


// ---- 1000f680 sub_1000F680
int __cdecl sub_1000F680(int a1, int a2, unsigned *A3_, int a4)
{
  char frame_[16] __attribute__((aligned(8)));
#define v29 (*(int *)(frame_ + 0))
#define i (*(int *)(frame_ + 12))
#define v34 (*(int *)(frame_ + 12))
  int v6; // ebx
  __int16 *v7; // edi
  __int16 *v8; // esi
  int v9; // edx
  int v10; // eax
  int v11; // ecx
  int v12; // eax
  __int16 *v13; // esi
  __int16 *v14; // ebp
  int v15; // eax
  int v16; // eax
  int v17; // ecx
  int v18; // eax
  int v19; // ecx
  int v20; // eax
  int v21; // ecx
  int v22; // eax
  int v23; // eax
  int v24; // eax
  int j; // ebx
  int v26; // edx
  int k; // eax
  __int16 v28; // bx

  __int16 *v30; // [esp+14h] [ebp-Ch]
  __int16 *v31; // [esp+14h] [ebp-Ch]
  __int16 *v32; // [esp+18h] [ebp-8h]


  int v35; // [esp+24h] [ebp+4h]
  int v36; // [esp+24h] [ebp+4h]
  __int16 *v37; // [esp+28h] [ebp+8h]
  int v38; // [esp+2Ch] [ebp+Ch]
  int v39; // [esp+2Ch] [ebp+Ch]

  v29 = 0;
  if ( A3_ == nullptr )
    return 0;
  v6 = (int)((__int16 *)(uintptr_t)A3_[9]);
  v7 = ((__int16 *)(uintptr_t)*A3_);
  v8 = &((__int16 *)(uintptr_t)A3_[3])[v6];
  v9 = ((int)((__int16 *)(uintptr_t)A3_[7]) - a1) >> a2;
  if ( a1 != 0 )
  {
    if ( a2 == 6 )
    {
      v14 = ((__int16 *)(uintptr_t)A3_[4]);
      v37 = ((__int16 *)(uintptr_t)A3_[8]);
      v35 = 2;
      v15 = a4 + (v6 & 0xFFFFFFFE);
    }
    else
    {
      if ( a2 == 2 )
      {
        v16 = v6 >> 2;
        v37 = ((__int16 *)(uintptr_t)A3_[8]);
        v8 = ((__int16 *)(uintptr_t)A3_[3]);
        v7 -= (_DWORD)v37 * (v6 >> 2);
        v30 = &((__int16 *)(uintptr_t)A3_[6])[2 * (v6 - (v6 >> 2))];
        v17 = v6 + (v6 >> 2);
        v34 = v17;
        if ( v6 > v9 )
        {
          v17 = v9 + v16;
          v29 = (int)((__int16 *)(uintptr_t)A3_[9]);
          v34 = v9 + v16;
        }
        v38 = v16 - v17 + v9;
        if ( v34 != 0 )
        {
          do
          {
            v18 = *(_DWORD *)v30 + *v7;
            v30 += 2;
            *v8 = sub_1000F3C0(v18);
            v7 += (int)v37;
            v8 += 4;
            --v34;
          }
          while ( v34 != 0 );
          v16 = v6 >> 2;
        }
        v9 = v38;
        v15 = a4 - 3 * v16;
        v19 = 4;
        v35 = 4;
      }
      else
      {
        v37 = ((__int16 *)(uintptr_t)A3_[8]);
        v31 = &((__int16 *)(uintptr_t)A3_[6])[2 * v6];
        v20 = (int)((__int16 *)(uintptr_t)A3_[9]);
        if ( v6 > v9 )
        {
          v20 = v9;
          v29 = (int)((__int16 *)(uintptr_t)A3_[9]);
        }
        v9 -= v20;
        v21 = v20;
        v22 = v20 - 1;
        v39 = v9;
        if ( v21 != 0 )
        {
          v36 = v22 + 1;
          do
          {
            v23 = *(_DWORD *)v31 + *v7;
            v31 += 2;
            *v8 = sub_1000F3C0(v23);
            v8 += 2;
            v7 += (int)v37;
            --v36;
          }
          while ( v36 != 0 );
          v9 = v39;
        }
        v15 = a4;
        v35 = 2;
        v19 = 2;
      }
      if ( v29 > 0 )
      {
        v24 = v29;
        do
        {
          v24 -= v19;
          *v8 = *v7;
          v8 += v19;
          v7 += (int)v37;
        }
        while ( v24 > 0 );
        return a4 << (v19 >> 1);
      }
      v14 = &((__int16 *)(uintptr_t)A3_[4])[4 * v6];
    }
  }
  else
  {
    v10 = -(a2 != 2);
    LOBYTE(v10) = v10 & 0xFE;
    v32 = &v7[((dword_100357B8 >> a2) + 128) << ((_BYTE)((__int16 *)(uintptr_t)A3_[8]) - 1)];
    v11 = v10 + 4;
    v37 = ((__int16 *)(uintptr_t)A3_[8]);
    v12 = v6 / (v10 + 4);
    v35 = v11;
    v13 = &v8[-v11];
    if ( v12 > 0 )
    {
      for ( i = v12; i != 0; --i )
      {
        *v13 = *v32;
        v13 -= v11;
        v32 += (int)v37;
      }
    }
    v7 = ((__int16 *)(uintptr_t)*A3_);
    v8 = &((__int16 *)(uintptr_t)A3_[3])[v6];
    v14 = &((__int16 *)(uintptr_t)A3_[4])[2 * v6];
    v15 = a4 + 2 * (v6 >> (v11 >> 1));
  }
  if ( v15 > v9 )
  {
    v29 = v15 - v9;
    v15 = v9;
  }
  if ( v15 > 0 )
  {
    for ( j = v15; j != 0; --j )
    {
      v26 = *(_DWORD *)v14;
      v14 += 2;
      *v8 = sub_1000F3C0(v26 + *v7);
      v7 += (int)v37;
      v8 += v35;
    }
  }
  if ( v29 != 0 )
  {
    for ( k = v29; k != 0; --k )
    {
      v28 = *v7;
      v7 += (int)v37;
      *v8 = v28;
      v8 += v35;
    }
  }
  return a4 << (v35 >> 1);
}
#undef v29
#undef i
#undef v34


// ---- 1000f980 sub_1000F980
int __cdecl sub_1000F980(int a1, int *a2, int a3)
{
  __int16 *v4; // esi
  int v5; // ebp
  __int16 *v6; // edi
  int v7; // ebp
  __int64 v8; // rax
  int v10; // edx
  __int16 *v11; // esi
  int *v12; // edi
  int v13; // ebp
  int v14; // ecx
  int v15; // edx
  int *v16; // edi
  double v17; // st7
  double v18; // st7
  int v19; // ecx
  int v20; // esi
  __int16 *v21; // [esp+10h] [ebp-4h]
  int v22; // [esp+18h] [ebp+4h]
  int v23; // [esp+18h] [ebp+4h]
  __int16 *v24; // [esp+1Ch] [ebp+8h]
  int v25; // [esp+1Ch] [ebp+8h]

  v4 = (__int16 *)a2[2];
  v5 = a2[9];
  if ( v4 != nullptr )
  {
    v6 = (__int16 *)a2[1];
    v7 = a2[3] + 2 * v5;
    if ( a3 != 0 )
    {
      v22 = 2 * a2[8];
      do
      {
        v24 = (__int16 *)v7;
        v7 += 2;
        v8 = (__int64)(sub_1000EF00(v24, &dbl_1001D988, (__int64)41.0) * 4.0);
        *v6 = sub_1000F3C0(v8 + *v4);
        v6 = (__int16 *)((char *)v6 + v22);
        v4 = (__int16 *)((char *)v4 + v22);
        --a3;
      }
      while ( a3 != 0 );
    }
    a2[2] = v4;
    return 0;
  }
  else
  {
    if ( a1 != 0 )
    {
      v14 = a2[3];
      v15 = a2[4];
      v13 = 2 * v5;
      v25 = a3;
      v11 = (__int16 *)(v14 + 2 * v13);
      v12 = (int *)(v15 + 4 * v13);
    }
    else
    {
      v10 = a2[4];
      v11 = (__int16 *)(a2[3] + 2 * v5);
      v25 = a3 + v5;
      v12 = (int *)(v10 + 4 * v5);
      v13 = 2 * v5;
    }
    if ( v25 >> 1 > 0 )
    {
      v23 = v25 >> 1;
      do
      {
        sub_1000F370(v11, (int)&unk_1001DAE8, (__int64)10.0);
        *v12 = *v11;
        v21 = v11 + 1;
        v16 = v12 + 1;
        v11 += 2;
        v17 = sub_1000F370(v21, (int)&unk_1001DAE8, (__int64)10.0);
        *v16 = (__int64)(v17 + v17);
        v12 = v16 + 1;
        --v23;
      }
      while ( v23 != 0 );
    }
    if ( (v25 & 1) != 0 )
    {
      v18 = sub_1000F370(v11, (int)&unk_1001DAE8, (__int64)10.0);
      *v12 = (__int64)(v18 + v18);
    }
    sub_10010320(a2[6], a2[4] + 4 * a3, v13);
    v19 = a2[5];
    v20 = 4 * v13 + a2[6];
    a2[6] = v20;
    if ( (v20 - v19) >> 2 >= 5 * v13 )
      a2[6] = v19;
    return 1;
  }
}

// ---- 100102f0 sub_100102F0
void __cdecl sub_100102F0(_WORD *a1, __int16 *a2, int a3)
{
  int v3; // edx
  __int16 v6; // si

  v3 = a3;
  if ( a3 > 0 )
  {
    do
    {
      v6 = *a2++;
      *a1++ = v6;
      --v3;
    }
    while ( v3 != 0 );
  }
}

// ---- 10010320 sub_10010320
void __cdecl sub_10010320(int *a1, int *a2, int a3)
{
  int v3; // edx
  int v6; // esi

  v3 = a3;
  if ( a3 > 0 )
  {
    do
    {
      v6 = *a2++;
      *a1++ = v6;
      --v3;
    }
    while ( v3 != 0 );
  }
}

// ---- 10010340 sub_10010340
int __cdecl sub_10010340(char *a1, int a2)
{
  int result; // eax
  char *v3; // edi
  int i; // ecx

  if ( a2 > 0 )
  {
    result = 0;
    memset(a1, 0, 4 * ((unsigned int)a2 >> 1));
    v3 = &a1[4 * ((unsigned int)a2 >> 1)];
    for ( i = a2 & 1; i != 0; --i )
    {
      *(_WORD *)v3 = 0;
      v3 += 2;
    }
  }
  return result;
}

// ---- 10010360 sub_10010360
int __cdecl sub_10010360(void *a1, int a2)
{
  int result; // eax

  if ( a2 > 0 )
  {
    memset(a1, 0, 4 * a2);
    return 0;
  }
  return result;
}

// ---- 10010380 sub_10010380
int __cdecl sub_10010380(int a1, int a2, int a3, int a4)
{
  if ( a3 < 1 || a3 > 2 )
    return -5;
  dword_100357FC = a3;
  dword_10035800 = a1;
  dword_100357F8 = a2;
  dword_10035810 = 0;
  dword_1003580C = 0;
  dword_100357F4 = 0;
  dword_10035804 = a4;
  sub_10010840(a2);
  return 1;
}

// ---- 100103e0 sub_100103E0
void sub_100103E0()
{
  int v0; // ecx
  int i; // edi
  int v2; // eax
  int v3; // eax
  int v4; // esi

  v0 = dword_10035810;
  if ( dword_10035810 != 0 )
  {
    for ( i = 0; i < 28; i += 4 )
    {
      v2 = *(int *)(i + v0);
      if ( v2 != 0 )
      {
        v3 = *(int *)(v2 + 24);
        if ( v3 != 0 )
        {
          do
          {
            v4 = *(int *)(v3 + 16);
            sub_10005A20(v3);
            v3 = v4;
          }
          while ( v4 != 0 );
          v0 = dword_10035810;
        }
        sub_10005A20(*(int *)(i + v0));
        v0 = dword_10035810;
      }
    }
    sub_10005A20(v0);
    dword_10035810 = 0;
  }
}

// ---- 10010450 sub_10010450
int __cdecl sub_10010450(unsigned int a1, int a2)
{
  int v2; // ecx
  int v3; // eax
  int result; // eax

  v2 = 0;
  if ( a1 > 6 )
    return 0;
  if ( dword_10035810 == 0 )
    return 0;
  v3 = *(int *)(dword_10035810 + 4 * a1);
  if ( v3 == 0 )
    return 0;
  for ( result = *(int *)(v3 + 24); result != 0; ++v2 )
  {
    if ( v2 >= a2 )
      break;
    result = *(int *)(result + 16);
  }
  return result;
}

// ---- 10010490 sub_10010490
int __cdecl sub_10010490(int a1)
{
  int v1; // edi
  int *v2; // ebx
  int result; // eax
  int v4; // esi
  int v5; // edi
  int v6; // esi
  int v7; // eax

  v1 = 0;
  v2 = (int *)sub_1000E300(0);
  if ( v2 == nullptr )
    return -2;
  if ( dword_10035810 != 0 || (v1 = sub_100105C0()) >= 0 )
  {
    do
    {
      v4 = *(char *)v2 - 1;
      if ( v2[2] != 0 )
      {
        if ( *(int *)(dword_10035810 + 4 * v4) == 0 )
        {
          *(int *)(dword_10035810 + 4 * v4) = sub_100059E0(32);
          if ( *(int *)(dword_10035810 + 4 * v4) == 0 )
            return -1;
          result = sub_100106C0(v4);
          if ( result < 0 )
            return result;
        }
        v5 = *(int *)(dword_10035810 + 4 * v4);
        v6 = dword_10065CB8 + 2 * ((dword_100357F4 >> v4) - (*(int *)(v5 + 12) >> v4));
        v7 = sub_10010750(v5, v2[1]);
        sub_10010780(v2, v7, a1);
        v1 = sub_10010B40(v6, v5);
        if ( v1 < 0 )
          return v1;
      }
      v2 = (int *)v2[5];
    }
    while ( v2 != nullptr );
  }
  return v1;
}

// ---- 10010570 sub_10010570
int __cdecl sub_10010570(int a1)
{
  int result; // eax
  int v2; // ecx
  int v3; // ecx

  result = dword_10035810;
  if ( dword_10035810 != 0 )
  {
    result = *(int *)(dword_10035810 + 4 * a1);
    if ( result != 0 )
    {
      v2 = *(int *)(result + 28);
      if ( v2 != 0 )
      {
        if ( *(int *)(v2 + 16) != 0 )
        {
          do
          {
            v3 = *(int *)(*(int *)(result + 28) + 16);
            *(int *)(result + 28) = v3;
          }
          while ( *(int *)(v3 + 16) != 0 );
        }
        return *(_WORD *)(*(int *)(result + 28) + 2) + 1;
      }
      else
      {
        return 0;
      }
    }
  }
  return result;
}

// ---- 100105c0 sub_100105C0
int sub_100105C0()
{
  char frame_[32] __attribute__((aligned(8)));
#define v4 ((_DWORD *)(frame_ + 4))
#define v5 (*(int *)(frame_ + 16))
#define v6 (*(int *)(frame_ + 20))
#define v7 (*(int *)(frame_ + 24))
#define v8 (*(int *)(frame_ + 28))
  unsigned int v1; // esi
  int v2; // eax
  int v3; // eax






  dword_10035810 = sub_10005A00(7, 4);
  if ( dword_10035810 == 0 )
    return -1;
  v1 = (dword_10035800 << 15) / 0xAC44u;
  v2 = sub_10010730(3308, v1);
  dword_1003580C = dword_100357F8 - v2;
  v4[0] = dword_10035804;
  v4[1] = v2;
  v4[2] = sub_10010730(882, v1);
  v4[3] = v5 = sub_10010730(441, v1);
  v4[4] = v6 = sub_10010730(220, v1);
  v4[5] = v7 = sub_10010730(1323, v1);
  v4[6] = v8 = sub_10010730(500, v1);
  sub_10010FE0(v4);
  v3 = v5 + v6 + v8;
  if ( v3 < v7 )
    v3 = v7;
  LOBYTE(v3) = v3 & 0xC0;
  dword_100357F4 = v3 + 64;
  dword_10035808 = sub_10010730(882, v1);
  return 1;
}
#undef v4
#undef v5
#undef v6
#undef v7
#undef v8


// ---- 100106c0 sub_100106C0
int __cdecl sub_100106C0(int a1)
{
  int *v1; // esi
  int v3; // eax

  v1 = ((int *)(uintptr_t)*(unsigned *)(dword_10035810 + 4 * a1));
  if ( v1 == nullptr )
    return -2;
  v3 = sub_100059E0(20);
  v1[6] = v3;
  if ( v3 == 0 )
    return -1;
  *(_WORD *)(v3 + 2) = 0;
  *(int *)(v3 + 4) = 0;
  *(int *)(v3 + 8) = 0;
  *(_BYTE *)v3 = 0;
  *(int *)(v3 + 12) = 0;
  *(int *)(v3 + 16) = 0;
  v1[1] = a1;
  v1[2] = 0;
  v1[4] = 0;
  v1[3] = 0;
  *v1 = 0;
  v1[5] = 0;
  v1[7] = v3;
  return 1;
}

// ---- 10010730 sub_10010730
signed int __cdecl sub_10010730(int a1, int a2)
{
  signed int result; // eax

  result = (unsigned int)(a2 * a1) >> 15;
  if ( result > dword_100357F8 )
    return dword_100357F8;
  return result;
}

// ---- 10010750 sub_10010750
int __cdecl sub_10010750(int a1, int a2)
{
  int v2; // edx
  int result; // eax

  v2 = a2 << *(int *)(a1 + 4);
  if ( v2 > dword_1003580C )
    v2 = dword_1003580C;
  result = *(int *)(a1 + 12) - dword_100357F4;
  if ( result < 0 )
    result = 0;
  *(int *)(a1 + 12) = v2;
  return result;
}

// ---- 10010780 sub_10010780
void __cdecl sub_10010780(int a1, int a2, int a3)
{
  char v3; // cl
  int v4; // eax
  _WORD *v5; // esi
  int v6; // edx
  int v7; // ecx
  __int16 *v8; // ecx
  int i; // edi
  int v10; // eax
  int v11; // edx
  int v12; // eax
  __int16 *v13; // ecx
  int v14; // edx
  int v15; // eax
  int v16; // eax
  __int16 v17; // dx

  v3 = *(_BYTE *)a1 - 1;
  if ( a1 != 0 && a3 >= 0 )
  {
    if ( a2 != 0 )
    {
      v5 = (_WORD *)dword_10065CB8;
      v4 = (dword_100357F4 + a3) >> v3;
    }
    else
    {
      v4 = a3 >> v3;
      v5 = (_WORD *)(dword_10065CB8 + 2 * (dword_100357F4 >> v3));
    }
    v6 = a2 >> v3;
    v7 = *(int *)(a1 + 8);
    if ( v7 != 0 )
    {
      if ( dword_100357FC == 2 )
      {
        v8 = (__int16 *)(v7 + 4 * v6);
        if ( v4 > 0 )
        {
          for ( i = v4; i != 0; --i )
          {
            v10 = *v8;
            v11 = v8[1];
            v8 += 2;
            if ( v10 < 0 )
              v10 = -v10;
            if ( v11 < 0 )
              v11 = -v11;
            v12 = (v11 + v10) >> 1;
            if ( v12 <= 0x7FFF )
              *v5 = v12;
            else
              *v5 = 0x7FFF;
            ++v5;
          }
        }
      }
      else
      {
        v13 = (__int16 *)(v7 + 2 * v6);
        v14 = v4;
        v15 = v4 - 1;
        if ( v14 != 0 )
        {
          v16 = v15 + 1;
          do
          {
            v17 = *v13++;
            *v5++ = v17;
            --v16;
          }
          while ( v16 != 0 );
        }
      }
    }
  }
}

// ---- 10010840 sub_10010840
int __cdecl sub_10010840(int a1)
{
  dword_10035828 = a1;
  dword_10035820 = 0;
  dword_10035814 = 0;
  dword_1003581C = 0;
  dword_10035830 = 0;
  dword_10035824 = 0;
  dword_10035818 = 0;
  dword_1003582C = 0;
  return 0;
}

// ---- 10010870 nullsub_1
void nullsub_1()
{
  ;
}

// ---- 10010880 sub_10010880
int __cdecl sub_10010880(int a1, int *a2)
{
  char frame_[24] __attribute__((aligned(8)));
#define v15 (*(int *)(frame_ + 4))
#define v16 (*(int *)(frame_ + 8))
#define v17 (*(int *)(frame_ + 12))
#define v18 (*(int *)(frame_ + 12))
#define v19 (*(int *)(frame_ + 16))
#define v20 (*(int *)(frame_ + 20))
  int v2; // ebp
  int *v4; // edi
  int v5; // ebx
  int v6; // esi
  int v7; // eax
  int v8; // eax
  int v9; // ebp
  int v10; // eax
  int v11; // edi
  int v12; // ebp
  int v13; // esi
  int v14; // eax







  v2 = a1;
  v19 = 0;
  if ( a1 == 0 )
    return 0;
  v4 = a2;
  if ( a2 == nullptr )
    return -2;
  v5 = a2[7];
  if ( v5 == 0 )
    return -2;
  v6 = a2[2];
  v20 = a2[3];
  if ( v6 != 0 )
  {
    v7 = *a2;
    v15 = a2[4];
  }
  else
  {
    sub_10011100(v5, 0, 0, 0, 0, dword_10035820, 0, 0);
    v6 = dword_10035820 >> 2;
    v15 = dword_10035820 - (dword_10035820 >> 2);
    v7 = sub_100111C0(a1, dword_10035820 >> 2);
  }
  v16 = v7;
  if ( v6 >= v20 )
  {
LABEL_41:
    v4[2] = v6;
    v4[4] = v15;
    *v4 = v16;
    v4[7] = v5;
    return 1;
  }
  while ( 1 )
  {
    if ( v15 == 0 )
    {
      v8 = dword_10035824;
      if ( v6 < dword_10035824 )
        v8 = v6;
      v16 = sub_100111C0(v2 + 2 * (v6 - v8), v8);
    }
    v9 = *(__int16 *)(v2 + 2 * v6);
    v17 = v9;
    if ( v9 < 0 )
    {
      v9 = -v9;
      v17 = v9;
    }
    if ( v9 > 1024 && (double)v16 * 1.8 < (double)v17 )
      break;
    if ( v15 < dword_10035824 )
      ++v15;
    else
      v15 = 0;
LABEL_40:
    if ( ++v6 >= v20 )
      goto LABEL_41;
    v2 = a1;
  }
  if ( v6 < dword_10035820 )
  {
    sub_10011100(v5, 0, 0, 0, 0, v6 + dword_10035820, 0, 0);
    v6 = dword_10035814;
    v15 = 0;
    goto LABEL_40;
  }
  if ( v6 >= dword_10035830 )
    v18 = v6 - dword_10035830;
  else
    v18 = 0;
  if ( v6 >= dword_1003581C )
    v10 = v6 - dword_1003581C;
  else
    v10 = 0;
  v11 = sub_10001000(a1, v18, v10, nullptr);
  if ( v11 == -1 )
  {
    v11 = sub_10001120(a1, v18, v6, nullptr);
    if ( v11 == -1 )
      v11 = v18;
  }
  if ( v11 > dword_10035818 && 547 * v9 < 1000 * sub_100111C0(a1 + 2 * (v11 - dword_10035818), dword_10035818) )
  {
    v4 = a2;
    ++v15;
    goto LABEL_40;
  }
  v12 = sub_10011060(a1, v6, &v19);
  v13 = (100 * ((v16 << 15) / v19)) >> 15;
  v14 = sub_100059E0(20);
  *(int *)(v5 + 16) = v14;
  if ( v14 != 0 )
  {
    *(int *)(v14 + 12) = v5;
    v5 = *(int *)(v5 + 16);
    sub_10011100(v5, v13, 0, *(_WORD *)(*(int *)(v5 + 12) + 2) + 1, v11, v12, *(int *)(v5 + 12), 0);
    v15 = 0;
    v6 = dword_10035814 + v11;
    v4 = a2;
    goto LABEL_40;
  }
  return -1;
}
#undef v15
#undef v16
#undef v17
#undef v18
#undef v19
#undef v20


// ---- 10010b40 sub_10010B40
int __cdecl sub_10010B40(int a1, int *a2)
{
  char frame_[48] __attribute__((aligned(8)));
#define v27 (*(int *)(frame_ + 0))
#define v28 (*(int *)(frame_ + 4))
#define v29 (*(int *)(frame_ + 8))
#define v30 (*(int *)(frame_ + 12))
#define i (*(int *)(frame_ + 16))
#define v32 (*(int *)(frame_ + 20))
#define v33 (*(int *)(frame_ + 24))
#define v34 ((char *)(frame_ + 28))
#define v35 (*(int *)(frame_ + 32))
#define v36 (*(int *)(frame_ + 36))
  int *v3; // esi
  int v4; // ebx
  int v5; // edi
  int v6; // eax
  char v7; // dl
  int v8; // ebp
  int v9; // edx
  int v10; // eax
  int v11; // edx
  int v12; // eax
  int v13; // eax
  int v14; // eax
  int v15; // ebp
  int v16; // eax
  int v17; // ecx
  int v18; // eax
  int v19; // esi
  int v20; // eax
  int v21; // eax
  char v22; // bp
  int v23; // eax
  int v24; // eax
  int v25; // edi
  int v26; // eax











  if ( a1 == 0 )
    return 0;
  v3 = a2;
  if ( a2 != nullptr && dword_1003582C != 0 )
  {
    v4 = a2[7];
    if ( v4 != 0 )
    {
      v5 = a2[2];
      v27 = a2[1];
      v33 = 1 << v27;
      v30 = a2[3];
      if ( v5 != 0 )
      {
        v8 = a2[4];
        v28 = *a2;
      }
      else
      {
        sub_10011140(a2[5], v34);
        v6 = v36;
        v7 = v34[0];
        ++a2[5];
        sub_10011100(v4, v7, 1, 0, v35, v6, 0, 0);
        v5 = dword_10035820 >> 2;
        v8 = dword_10035820 - (dword_10035820 >> 2);
        v28 = sub_100111C0(a1, dword_10035820 >> 2 >> v27);
      }
      for ( i = sub_10011140(a2[5], v34); v34[0] < 0; i = sub_10011140(v9, v34) )
      {
        v9 = a2[5] + 1;
        a2[5] = v9;
      }
      if ( v5 >= v30 )
      {
LABEL_66:
        v3[2] = v5;
        v3[4] = v8;
        *v3 = v28;
        v3[7] = v4;
        return 1;
      }
      while ( 1 )
      {
        if ( v5 <= i )
        {
          if ( v8 == 0 )
          {
            v13 = dword_10035824;
            if ( v5 < dword_10035824 )
              v13 = v5;
            v28 = sub_100111C0(a1 + 2 * ((v5 - v13) >> v27), v13 >> v27);
          }
          v14 = *(__int16 *)(a1 + 2 * (v5 >> v27));
          v32 = v14;
          if ( v14 < 0 )
          {
            v14 = -v14;
            v32 = v14;
          }
          if ( v14 <= 1024 || v14 >> 1 <= v28 )
          {
            if ( v8 < dword_10035824 )
              v8 += v33;
            else
              v8 = 0;
            goto LABEL_65;
          }
          if ( v5 >= dword_10035820 )
          {
            if ( v5 >= dword_10035814 )
            {
              if ( v5 >= dword_10035830 )
                v15 = v5 - dword_10035830;
              else
                v15 = 0;
              if ( v5 >= dword_1003581C )
                v16 = v5 - dword_1003581C;
              else
                v16 = 0;
              v17 = v3[1];
              if ( v17 != 0 )
                v18 = sub_10001240(a1, v15, v16, nullptr, v27, v17 + 1);
              else
                v18 = sub_10001000(a1, v15, v16, nullptr);
              v19 = v18;
              v29 = sub_10011030(v5);
              if ( v19 == -1 )
              {
                v20 = a2[1];
                v21 = v20 != 0 ? sub_10001550(a1, v15, v5, nullptr, v27, v20 + 1) : sub_10001120(a1, v15, v5, nullptr);
                v19 = v21;
                if ( v21 == -1 )
                  v19 = v15;
              }
              if ( v19 <= dword_10035818 )
              {
                v22 = v27;
              }
              else
              {
                v22 = v27;
                if ( 480 * v32 < 1000 * sub_100111C0(a1 + 2 * ((v19 - dword_10035818) >> v27), dword_10035818 >> v27) )
                {
                  v3 = a2;
                  v8 = 0;
                  goto LABEL_65;
                }
              }
              if ( v29 <= v19 )
                v29 = v19 + dword_10035820;
              v23 = v30;
              if ( v30 >= v29 )
                v23 = v29;
              v24 = (v23 - v19) >> v22;
              if ( v24 > 0 )
                v25 = sub_100111C0(a1 + 2 * (v19 >> v22), v24);
              else
                v25 = *(__int16 *)(a1 + 2 * (v19 >> v22));
              v26 = sub_100059E0(20);
              *(int *)(v4 + 16) = v26;
              if ( v26 == 0 )
                return -1;
              *(int *)(v26 + 12) = v4;
              v4 = *(int *)(v4 + 16);
              sub_10011100(
                v4,
                (100 * ((v28 << 15) / v25)) >> 15,
                1,
                *(_WORD *)(*(int *)(v4 + 12) + 2) + 1,
                v19,
                v29,
                *(int *)(v4 + 12),
                0);
              v8 = 0;
              v5 = dword_10035814 + v19;
              v3 = a2;
            }
            else
            {
              v5 = dword_10035814;
              v8 = 0;
            }
          }
          else
          {
            sub_10011100(v4, 0, 1, 0, 0, v5 + dword_10035820, 0, 0);
            v5 = dword_10035814;
            v8 = 0;
          }
        }
        else
        {
          if ( *(int *)(v4 + 16) == 0 )
          {
            v10 = sub_100059E0(20);
            *(int *)(v4 + 16) = v10;
            if ( v10 == 0 )
              return -1;
            sub_10011100(v10, v34[0], 1, *(_WORD *)(v4 + 2) + 1, v35, v36, v4, 0);
          }
          v4 = *(int *)(v4 + 16);
          v8 = 0;
          v5 = dword_10035814 + v35 - 1;
          do
          {
            v11 = v3[5] + 1;
            v3[5] = v11;
            i = sub_10011140(v11, v34);
          }
          while ( v34[0] < 0 );
          if ( v5 > v35 )
          {
            v5 = v35;
            if ( v35 >= v30 )
            {
              v12 = sub_100059E0(20);
              *(int *)(v4 + 16) = v12;
              if ( v12 == 0 )
                return -1;
              sub_10011100(v12, v34[0], 1, *(_WORD *)(v4 + 2) + 1, v35, v36, v4, 0);
            }
          }
        }
LABEL_65:
        v5 += v33;
        if ( v5 >= v30 )
          goto LABEL_66;
      }
    }
  }
  return -2;
}
#undef v27
#undef v28
#undef v29
#undef v30
#undef i
#undef v32
#undef v33
#undef v34
#undef v35
#undef v36


// ---- 10010fe0 sub_10010FE0
int __cdecl sub_10010FE0(int *a1)
{
  int result; // eax

  dword_1003582C = *a1;
  dword_10035814 = a1[1];
  dword_10035820 = a1[2];
  dword_1003581C = a1[3];
  dword_10035830 = a1[4];
  dword_10035824 = a1[5];
  result = a1[6];
  dword_10035818 = result;
  return result;
}

// ---- 10011030 sub_10011030
int __cdecl sub_10011030(int a1)
{
  if ( dword_10035814 + a1 < dword_10035828 )
    return dword_10035820 + a1;
  else
    return (dword_10035828 + a1) >> 1;
}

// ---- 10011060 sub_10011060
int __cdecl sub_10011060(int a1, int a2, int *a3)
{
  int v3; // esi
  int v5; // esi
  int v6; // eax
  int v7; // ecx

  if ( a2 + dword_10035814 < dword_10035828 )
  {
    v5 = dword_10035820 + a2;
    *a3 = sub_100111C0(a1 + 2 * a2, dword_10035820);
    v6 = sub_100111C0(a1 + 2 * v5, dword_10035820);
    if ( 6 * *a3 < v6 )
    {
      v7 = dword_10035820;
      *a3 = v6;
      v5 += v7;
    }
    return v5;
  }
  else
  {
    if ( a2 + 2 * dword_10035820 + dword_10035820 >= dword_10035828 )
      v3 = (dword_10035828 + a2) >> 1;
    else
      v3 = dword_10035820 + a2;
    *a3 = sub_100111C0(a1 + 2 * a2, v3 - a2);
    return v3;
  }
}

// ---- 10011100 sub_10011100
int __cdecl sub_10011100(int a1, char a2, char a3, __int16 a4, int a5, int a6, int a7, int a8)
{
  int result; // eax

  result = a1;
  if ( a1 != 0 )
  {
    *(_BYTE *)a1 = a2;
    *(_BYTE *)(a1 + 1) = a3;
    *(_WORD *)(a1 + 2) = a4;
    *(int *)(a1 + 4) = a5;
    *(int *)(a1 + 8) = a6;
    *(int *)(a1 + 12) = a7;
    *(int *)(a1 + 16) = a8;
  }
  return result;
}

// ---- 10011140 sub_10011140
int __cdecl sub_10011140(int a1, int a2)
{
  int result; // eax
  int v3; // edx
  int v4; // eax
  int v5; // eax
  int v6; // eax

  if ( dword_1003582C != 0 )
  {
    if ( a1 >= *(int *)dword_1003582C )
    {
      result = dword_10035828;
      *(_BYTE *)a2 = 0;
    }
    else
    {
      v3 = *(int *)(dword_1003582C + 8 * a1 + 4);
      v4 = dword_1003582C + 8 * a1 + 4;
      *(int *)(a2 + 4) = v3;
      v5 = *(int *)(v4 + 4);
      if ( v3 == v5 )
      {
        v6 = dword_10035820;
        *(_BYTE *)a2 = 127;
        *(int *)(a2 + 8) = v3 + v6;
      }
      else
      {
        *(int *)(a2 + 8) = v5;
        *(_BYTE *)a2 = 0;
      }
      return v3 - dword_10035814;
    }
  }
  else
  {
    *(int *)(a2 + 4) = 0;
    *(int *)(a2 + 8) = dword_10035820;
    *(_BYTE *)a2 = 0;
    return dword_10035828;
  }
  return result;
}

// ---- 100111c0 sub_100111C0
int __cdecl sub_100111C0(__int16 *a1, int a2)
{
  __int16 *v2; // edx
  int result; // eax
  int i; // esi
  int v5; // ecx

  v2 = a1;
  result = 0;
  if ( a1 == nullptr )
    return -1;
  if ( a2 != 0 )
  {
    for ( i = a2; i != 0; --i )
    {
      v5 = *v2;
      if ( *v2 < 0 )
        v5 = -v5;
      ++v2;
      if ( v5 > result )
        result = v5;
    }
  }
  return result;
}

// ---- 10011200 sub_10011200
int __cdecl sub_10011200(int a1, int a2)
{
  dword_10035890 = a2;
  dword_10035834 = 0;
  if ( sub_10012D10() == 0 )
    return -1;
  dword_10035880 = 0;
  dword_1003589C = 0;
  dword_100358A4 = 0;
  dword_10035874 = 0;
  dword_10035848 = a1;
  dword_10035858 = 16;
  dword_10035870 = 0;
  dword_10035884 = 0;
  dword_10035868 = 0;
  dword_10035864 = 1;
  dword_1003587C = 0;
  dword_10035894 = 0;
  dword_10035838 = 0;
  dword_10035850 = 0;
  dword_1003585C = 0;
  dword_10035840 = 0;
  dword_1003583C = 0;
  dword_1003588C = 0;
  dword_10035860 = 0;
  dword_1003584C = 0;
  dword_10035844 = 0;
  dword_10035898 = 0;
  dword_100358A8 = 0;
  dword_10035854 = 0;
  dword_100358A0 = 1;
  dword_10035888 = 1;
  dword_1003589C = sub_10005A00(a1, 4);
  if ( dword_1003589C == 0 )
    return -1;
  dword_100358A4 = sub_100059E0(128);
  return dword_100358A4 != 0 ? 1 : -1;
}

// ---- 10011300 sub_10011300
int (__cdecl *sub_10011300())(int)
{
  int *v0; // esi
  int *v1; // edi
  int (__cdecl *result)(int); // eax

  v0 = (int *)dword_10035834;
  if ( dword_10035834 != 0 )
  {
    do
    {
      v1 = (int *)v0[1];
      sub_10005A20(*v0);
      sub_10005A20((int)v0);
      v0 = v1;
    }
    while ( v1 != nullptr );
  }
  dword_10035834 = 0;
  if ( dword_1003589C != 0 )
  {
    sub_10005A20(dword_1003589C);
    dword_1003589C = 0;
  }
  result = (int (__cdecl *)(int))dword_100358A4;
  if ( dword_100358A4 != 0 )
  {
    result = sub_10005A20(dword_100358A4);
    dword_100358A4 = 0;
  }
  return result;
}

// ---- 10011370 sub_10011370
int __cdecl sub_10011370(int a1, int a2)
{
  int v2; // ecx
  int result; // eax

  v2 = 0;
  if ( dword_1003589C == 0 || a1 >= dword_10035848 || a1 < 0 )
    return 0;
  for ( result = *(int *)(dword_1003589C + 4 * a1); result != 0; ++v2 )
  {
    if ( v2 >= a2 )
      break;
    result = *(int *)(result + 12);
  }
  return result;
}

// ---- 100113b0 sub_100113B0
int __cdecl sub_100113B0(int a1, int a2, int a3)
{
  char frame_[16] __attribute__((aligned(8)));
#define v20 (*(int *)(frame_ + 4))
#define v21 (*(int *)(frame_ + 8))
#define v22 (*(int *)(frame_ + 12))
  int v3; // esi
  int v4; // ebp
  int v5; // ebx
  int v6; // ebx
  int v7; // edx
  int v8; // eax
  int result; // eax
  int v10; // esi
  int v11; // ecx
  int v12; // ebp
  int v13; // edi
  int v14; // eax
  int v15; // esi
  int v16; // ecx
  int v17; // eax
  int v18; // edx
  int v19; // edi




  v3 = a1;
  v20 = 0;
  if ( a1 == 0 || a3 == 0 )
    return -2;
  dword_100358AC = a3;
  dword_10035880 = a1;
  sub_100123B0();
  v4 = *(int *)(dword_100358AC + 96);
  v5 = *(int *)(dword_100358AC + 72) >> 1;
  v21 = v4;
  v6 = (3 << dword_1003587C) + v5;
  if ( *(int *)(dword_100358AC + 88) != 0 )
  {
    sub_10012AB0(a2, v6);
  }
  else
  {
    v7 = *(int *)(dword_100358AC + 92);
    dword_10035840 = 0;
    dword_10035894 = v7;
    v8 = sub_10001550(v3, v7, dword_10035838, &dword_10035840, dword_1003587C, *(int *)dword_100358AC);
    dword_10035868 = v8;
    if ( v8 < dword_10035894
      || v8 + *(int *)(dword_100358AC + 76) >= v4
      || v8 > dword_10035894 + *(int *)(dword_100358AC + 32) )
    {
      v8 = dword_10035894;
      dword_10035868 = dword_10035894;
    }
    if ( *(int *)(dword_1003589C + 4 * *(int *)(dword_100358AC + 4)) != 0 )
    {
      a2 = sub_100118A0(a2, v8, 0x8000, 0);
      if ( a2 == 0 )
        return dword_10035888;
    }
    else
    {
      if ( dword_1003586C == 0 )
        return -1;
      if ( sub_10012CD0() == 0 )
        return dword_10035888;
      a2 = dword_1003586C;
      dword_1003586C = *(int *)(dword_1003586C + 12);
      *(_BYTE *)a2 = 1;
      *(_BYTE *)(a2 + 1) = 0;
      *(_WORD *)(a2 + 2) = 0;
      *(int *)(a2 + 4) = dword_10035868;
      *(int *)(a2 + 8) = 0;
      *(int *)(a2 + 12) = 0;
      *(int *)(dword_1003589C + 4 * *(int *)(dword_100358AC + 4)) = a2;
    }
    sub_100124C0(&v20, v6);
  }
  v10 = dword_10035884 + dword_10035868;
  if ( dword_10035884 + dword_10035868 >= v4 )
  {
    v20 = 1;
    result = sub_10012940(&a2, 0);
    if ( result < 0 )
    {
      if ( result == -5 )
        goto LABEL_67;
      return result;
    }
  }
  v11 = dword_10035838;
  if ( v10 >= dword_10035838 )
    goto LABEL_68;
  v22 = *(int *)(dword_100358AC + 72);
  v12 = (v22 >> 1) - dword_10035864;
  while ( 1 )
  {
    v13 = dword_10035898;
    if ( dword_10035878 == -20000 )
    {
      a3 = 9990;
      dword_10035878 = sub_10011E30(&a1);
LABEL_38:
      result = a3;
      goto LABEL_39;
    }
    v14 = sub_10012890();
    v11 = dword_10035838;
    v15 = v14;
    if ( v14 + v6 > dword_10035838 )
    {
      if ( *(int *)(dword_100358AC + 100) > 0 || *(int *)(dword_100358AC + 112) < *(int *)(dword_100358AC + 116) )
        goto LABEL_68;
      if ( dword_10035868 - *(int *)(dword_100358AC + 92) <= *(int *)(dword_100358AC + 28)
        && dword_10035838 != v21 )
      {
        goto LABEL_70;
      }
      dword_10035878 = -20000;
      goto LABEL_63;
    }
    result = sub_10011B70(v14, v22, &a1);
    a3 = result;
    if ( result < -10000 )
    {
      if ( result != -20000 )
        return result;
      if ( v20 == 0 )
      {
        result = sub_10012BC0(v15, v22, &a1, v12);
        a3 = result;
        if ( result == -15002 )
          goto LABEL_67;
      }
    }
    if ( result < v13 )
    {
      v13 = sub_10011A40(v13, &a1, &a3);
      goto LABEL_38;
    }
LABEL_39:
    if ( result == 10000 )
    {
      if ( dword_10035878 != -20000 )
      {
        v16 = *(int *)(dword_100358AC + 76);
        if ( a1 - dword_10035868 < v16 )
          a1 = dword_10035868 + v16;
      }
    }
    else if ( result == -20000
           && v20 == 1
           && (*(int *)(dword_100358AC + 100) > 0
            || *(int *)(dword_100358AC + 112) < *(int *)(dword_100358AC + 116)) )
    {
      goto LABEL_67;
    }
    if ( result + 500 < v13 )
    {
      v17 = sub_10011F40(a2, &a1, result, v20);
      if ( dword_10035878 < 0 )
      {
        if ( dword_10035878 == -5 )
          goto LABEL_67;
        if ( dword_10035878 != -20000 )
          return dword_10035878;
      }
    }
    else
    {
      v17 = sub_10012200(a1, result - v13);
      if ( dword_10035878 != -20000 )
        dword_10035878 = 0;
    }
    a2 = sub_100118A0(a2, a1, v17, 0);
    if ( a2 == 0 )
      return dword_10035888;
    v18 = a1;
    v19 = v21;
    dword_10035868 = a1;
    if ( a1 + dword_10035884 >= v21 )
    {
      v20 = 1;
      result = sub_10012940(&a2, 0);
      if ( result < 0 )
        break;
      v18 = dword_10035868;
    }
    v11 = dword_10035838;
    v15 = dword_10035884 + v18;
    if ( dword_10035884 + v18 + v6 >= dword_10035838 )
    {
      if ( dword_10035838 == v19 )
        v20 = 1;
      if ( dword_1003583C <= 0 )
        goto LABEL_68;
      v15 = v12 + dword_1003583C + v18;
      if ( v15 > dword_10035838 )
        goto LABEL_68;
      dword_10035870 = dword_1003583C - v12;
      dword_10035884 = v12 + dword_1003583C;
      sub_10011970(v12 + dword_1003583C);
      v11 = dword_10035838;
    }
LABEL_63:
    if ( v15 >= v11 )
      goto LABEL_68;
  }
  if ( result == -5 )
  {
LABEL_67:
    v11 = dword_10035838;
LABEL_68:
    if ( v11 == v21 )
      v20 = 1;
LABEL_70:
    if ( (int)sub_100125E0(a2, v20) >= 0 )
      return 1;
    else
      return dword_10035888;
  }
  return result;
}
#undef v20
#undef v21
#undef v22


// ---- 10011880 sub_10011880
int __cdecl sub_10011880(int a1)
{
  dword_10035838 = a1;
  return a1;
}

// ---- 100118a0 sub_100118A0
int __cdecl sub_100118A0(int a1, int a2, int a3, char a4)
{
  int v4; // esi
  int result; // eax
  int v6; // eax
  __int16 v7; // di
  int *v8; // eax

  v4 = a1;
  if ( a1 == 0 )
  {
    dword_10035888 = -2;
    return 0;
  }
  v6 = dword_100358A0;
  if ( dword_100358A0 != 0 && dword_100358A0 != 3 )
  {
    v7 = a3;
    if ( (a3 != 0 || *(_WORD *)(a1 + 2) != 0) && dword_100358A0 != 2 )
    {
      result = sub_10012CD0();
      if ( result == 0 )
        return result;
      if ( a3 == 0x8000 )
        v7 = 0;
      *(int *)(a1 + 12) = dword_1003586C;
      *(int *)(dword_1003586C + 8) = a1;
      v4 = dword_1003586C;
      v8 = (int *)(dword_1003586C + 12);
      dword_1003586C = *(int *)(dword_1003586C + 12);
      *(_BYTE *)v4 = 1;
      *(_BYTE *)(v4 + 1) = a4;
      *(_WORD *)(v4 + 2) = v7;
      *(int *)(v4 + 4) = a2;
      *v8 = 0;
    }
    else
    {
      *(_BYTE *)a1 = 1;
      *(_BYTE *)(a1 + 1) = a4;
      *(_WORD *)(a1 + 2) = a3;
      *(int *)(a1 + 4) = a2;
      *(int *)(a1 + 12) = 0;
    }
    v6 = dword_100358A0;
  }
  dword_100358A0 = (v6 == 3) + 1;
  return v4;
}

// ---- 10011970 sub_10011970
int __cdecl sub_10011970(int a1)
{
  int v1; // ebx
  int result; // eax
  int v3; // ecx

  v1 = dword_10035870;
  result = *(int *)(dword_100358AC + 76);
  if ( dword_10035870 < result )
  {
    v1 = *(int *)(dword_100358AC + 76);
    dword_10035870 = v1;
  }
  if ( v1 <= 0 )
  {
    v1 = 1;
    dword_10035870 = 1;
  }
  v3 = dword_10035884;
  if ( v1 < dword_10035884 )
    goto LABEL_8;
  if ( v1 >= *(int *)(dword_100358AC + 32) )
  {
    result = dword_10035884 >> 1;
    dword_10035870 = dword_10035884 >> 1;
LABEL_8:
    if ( v3 > *(int *)(dword_100358AC + 28) )
    {
      result = a1;
      if ( v3 < a1
        && a1 + dword_10035868 < *(int *)(dword_100358AC + 96)
                               + (-3 << dword_1003587C)
                               - (*(int *)(dword_100358AC + 72) >> 1) )
      {
        dword_10035884 = a1;
      }
    }
    return result;
  }
  v3 = 2 * dword_10035884;
  dword_10035884 = v3;
  result = *(int *)(dword_100358AC + 96);
  if ( v3 + dword_10035864 + dword_10035868 <= result )
    goto LABEL_8;
  result = result - dword_10035864 - dword_10035868;
  dword_10035884 = result;
  if ( result > *(int *)(dword_100358AC + 76) )
  {
    result >>= 1;
    dword_10035870 = result;
    if ( result < *(int *)(dword_100358AC + 76) )
      dword_10035870 = *(int *)(dword_100358AC + 76);
  }
  else
  {
    dword_10035884 = v1;
  }
  return result;
}

// ---- 10011a40 sub_10011A40
int __cdecl sub_10011A40(int a1, int *a2, int *a3)
{
  __int16 *v3; // esi
  int result; // eax
  int v5; // eax
  int v6; // eax

  v3 = (__int16 *)(dword_10035880 + 2 * (dword_10035868 >> dword_1003587C));
  if ( v3 == nullptr )
    return -2;
  if ( *v3 > 1000 )
    return a1;
  v5 = sub_10012C90(dword_10035880 + 2 * (dword_10035868 >> dword_1003587C), dword_10035870 >> dword_1003587C);
  if ( v5 >= 500 )
    goto LABEL_11;
  if ( v5 < 10 )
  {
    if ( (int)sub_10012C90(&v3[dword_10035870 >> dword_1003587C], (dword_10035884 - dword_10035870) >> dword_1003587C) >= 10 )
      v6 = dword_10035870 + dword_10035868;
    else
      v6 = dword_10035884 + dword_10035868;
    *a2 = v6;
    *a3 = 9990;
    dword_1003588C = 0;
    dword_10035860 = 0;
LABEL_11:
    result = a1;
    goto LABEL_12;
  }
  if ( v5 < 50 )
  {
    result = 1000;
    goto LABEL_16;
  }
  if ( v5 >= 100 )
  {
    if ( v5 >= 200 )
    {
      if ( v5 >= 300 )
      {
        if ( v5 >= 400 )
          result = a1 - 1000;
        else
          result = a1 - 2000;
      }
      else
      {
        result = a1 - 3000;
      }
    }
    else
    {
      result = a1 - 5000;
    }
  }
  else
  {
    result = a1 - 7000;
  }
LABEL_12:
  if ( result < 1000 )
    return 1000;
LABEL_16:
  if ( result > dword_10035898 )
    return dword_10035898;
  return result;
}

// ---- 10011b70 sub_10011B70
int __cdecl sub_10011B70(int a1, int a2, int *a3)
{
  char frame_[48] __attribute__((aligned(8)));
#define v18 (*(int *)(frame_ + 4))
#define v19 (*(int *)(frame_ + 4))
#define v20 (*(int *)(frame_ + 8))
#define v21 (*(double *)(frame_ + 16))
#define v22 (*(double *)(frame_ + 16))
#define v23 (*(double *)(frame_ + 24))
#define v24 (*(double *)(frame_ + 32))
#define v25 (*(double *)(frame_ + 40))
  int v3; // eax
  int v4; // esi
  int result; // eax
  int v6; // ebx
  int v7; // edi
  double v8; // st7
  int v9; // edx
  int v10; // edi
  __int16 *v11; // edi
  int v12; // ebx
  int v13; // edi
  int v14; // esi
  double v15; // st7
  double v16; // st6
  __int64 v17; // rax









  v3 = dword_10035868;
  v4 = dword_10035870 + dword_10035868;
  v20 = -10000;
  v24 = 0.0;
  v21 = (double)(dword_10035868 - (a2 >> 1)) / (double)dword_10035864;
  if ( dword_10035870 + dword_10035868 > a1 )
    return -15001;
  v6 = 0;
  v7 = 0;
  v18 = 0;
  if ( a2 <= 0 )
    goto LABEL_7;
  do
  {
    v8 = ((double (*)())(uintptr_t)(unsigned)dword_10035874)(
           dword_10035880,
           (double)v18 + v21);
    *(double *)(dword_100358A4 + 8 * v7) = v8;
    v6 += dword_10035864;
    v18 = ++v7;
    v24 = v8 * v8 + v24;
  }
  while ( v6 < a2 );
  if ( v24 == 0.0 )
  {
    v3 = dword_10035868;
LABEL_7:
    v9 = v3 + v6;
    v10 = (v3 >> dword_1003587C) + v7;
    if ( v3 + v6 <= a1 )
    {
      v11 = (__int16 *)(dword_10035880 + 2 * v10);
      do
      {
        if ( (double)*v11 != 0.0 )
          break;
        ++v11;
        v9 += dword_10035864;
      }
      while ( v9 <= a1 );
    }
    *a3 = v9 - dword_10035864;
    return 10000;
  }
  if ( v4 < a1 )
  {
    do
    {
      v12 = sub_10001550(dword_10035880, v4, a1, &dword_10035840, dword_1003587C, *(int *)dword_100358AC);
      if ( v12 == -1 )
      {
        if ( dword_10035840 >= 0 )
          break;
        v12 = v4;
      }
      v23 = 0.0;
      v25 = 0.0;
      v22 = (double)(v12 - (a2 >> 1)) / (double)dword_10035864;
      if ( v22 < 0.0 )
        v22 = 0.0;
      v13 = 0;
      v14 = 0;
      v19 = 0;
      do
      {
        v15 = ((double (*)())(uintptr_t)(unsigned)dword_10035874)(
                dword_10035880,
                (double)v19 + v22);
        v16 = v15 * *(double *)(dword_100358A4 + 8 * v14);
        v13 += dword_10035864;
        v19 = ++v14;
        v25 = v16 + v25;
        v23 = v15 * v15 + v23;
      }
      while ( v13 < a2 );
      if ( v23 == 0.0 )
      {
        *a3 = v12;
        return 1000;
      }
      v17 = (__int64)(v25 / (v23 + v24) * 20000.0);
      if ( (int)v17 > v20 )
      {
        v20 = 10000;
        if ( (int)v17 <= 10000 )
          v20 = (__int64)(v25 / (v23 + v24) * 20000.0);
        *a3 = v12;
        if ( v20 >= 9990 )
          break;
      }
      v4 = dword_10035864 + v12;
    }
    while ( dword_10035864 + v12 < a1 );
    result = v20;
    if ( v20 != -10000 )
      return result;
  }
  return -20000;
}
#undef v18
#undef v19
#undef v20
#undef v21
#undef v22
#undef v23
#undef v24
#undef v25


// ---- 10011e30 sub_10011E30
int __cdecl sub_10011E30(int *a1)
{
  int v1; // esi
  int v2; // eax
  int v3; // eax
  int v4; // eax
  int v6; // eax

  v1 = *(int *)(dword_100358AC + 120);
  if ( (int)sub_10012C90(dword_10035880 + 2 * (dword_10035868 >> dword_1003587C), dword_10035870 >> dword_1003587C) >= 100 )
    v2 = *(int *)(dword_100358AC + 80);
  else
    v2 = dword_10035870;
  v3 = dword_10035868 + v2;
  *a1 = v3;
  if ( v1 != 0 )
  {
    if ( v3 < v1 )
    {
      *(int *)(dword_100358AC + 120) = v1;
      return -20000;
    }
    else
    {
      *a1 = v1;
      dword_10035884 = dword_10035844;
      dword_10035870 = dword_1003584C;
      v6 = *(int *)(dword_100358AC + 100);
      dword_100358A0 = 2;
      dword_10035868 -= v6;
      *(int *)(dword_100358AC + 120) = 0;
      return 0;
    }
  }
  else
  {
    v4 = sub_10001550(dword_10035880, v3, dword_10035838, &dword_10035840, dword_1003587C, *(int *)dword_100358AC);
    dword_10035884 = dword_10035870;
    if ( v4 == -1 )
      v4 = dword_10035838;
    *(int *)(dword_100358AC + 120) = v4;
    return -20000;
  }
}

// ---- 10011f40 sub_10011F40
int __cdecl sub_10011F40(int a1, int *a2, int a3, int a4)
{
  int *v4; // eax
  int v5; // ebx
  int v6; // ecx
  int v7; // edx
  int v8; // edi
  int v9; // esi
  int result; // eax
  int v11; // ecx
  int v12; // edi
  int v13; // ecx

  v4 = (int *)dword_100358AC;
  v5 = 0;
  if ( *(int *)(dword_100358AC + 68) < a3 )
  {
    *(int *)(dword_100358AC + 112) = dword_10035868;
    *(int *)(dword_100358AC + 116) = *a2;
    *(int *)(dword_100358AC + 68) = a3;
    v4 = (int *)dword_100358AC;
  }
  v6 = dword_10035868;
  v7 = dword_10035850;
  v8 = dword_10035868 + dword_10035884;
  v9 = dword_10035850;
  if ( v4[19] <= 0 )
  {
LABEL_8:
    if ( v9 - v7 > v4[7] )
    {
      if ( v4[25] >= 0 )
      {
        if ( v4[29] > v7 )
          goto LABEL_26;
        dword_1003583C = 0;
        dword_10035854 = 0;
        if ( a4 == 1 )
        {
          dword_10035878 = -5;
          return 0;
        }
      }
      else
      {
        if ( v9 - v7 > v4[8] || a4 != 0 )
        {
          if ( v4[17] <= 0 )
          {
            *a2 = dword_10035868;
            dword_10035878 = -20000;
            return 0;
          }
          goto LABEL_26;
        }
        dword_1003583C = 0;
      }
    }
    if ( v5 != 1 )
    {
      result = 0;
LABEL_36:
      if ( dword_1003583C == 0 )
      {
        dword_10035870 = dword_1003584C;
        dword_10035884 = dword_10035844;
      }
      *a2 = v9;
      return result;
    }
LABEL_26:
    v11 = v4[28];
    dword_10035868 = v11;
    v9 = v4[29];
    v12 = v9 - v11;
    if ( v7 < v11 || v4[25] < 0 )
    {
      sub_100118A0(a1, v11, 0, 0);
      v4 = (int *)dword_100358AC;
    }
    else if ( *(_WORD *)(a1 + 2) == 0 )
    {
      dword_100358A0 = 2;
    }
    v13 = 10 * v4[25];
    if ( v13 < 8 * v12 || v13 > 12 * v12 )
    {
      dword_1003583C = 0;
      dword_10035854 = 0;
    }
    result = sub_10012850(v9, v4[23], -1);
    dword_10035850 = v9;
    *(int *)(dword_100358AC + 100) = v12;
    *(int *)(dword_100358AC + 68) = -10000;
    goto LABEL_36;
  }
  while ( 1 )
  {
    v9 = sub_10001550(dword_10035880, v6 + (dword_10035864 >> 1), v8, &dword_10035840, dword_1003587C, *v4);
    v4 = (int *)dword_100358AC;
    if ( v9 == -1 || *(int *)(dword_100358AC + 100) < 0 && v9 + dword_10035884 > *(int *)(dword_100358AC + 96) )
      break;
    v7 = dword_10035850;
    v6 = v9;
    if ( v9 - dword_10035850 >= *(int *)(dword_100358AC + 76) )
      goto LABEL_8;
  }
  if ( *(int *)(dword_100358AC + 68) > 0 )
  {
    v7 = dword_10035850;
    v5 = 1;
    v9 = dword_10035850;
    goto LABEL_8;
  }
  dword_10035840 = 0;
  dword_10035870 = dword_1003584C;
  dword_100358A0 = dword_100358A0 != 2 ? 0 : 3;
  dword_10035884 = dword_10035844;
  dword_1003583C = 0;
  if ( *(int *)(dword_100358AC + 100) >= 0 )
  {
    *a2 = dword_10035850;
    if ( *(_WORD *)(a1 + 2) == 0 )
      dword_100358A0 = 3;
    dword_10035878 = -20000;
    return 0;
  }
  else
  {
    *a2 = dword_10035868;
    dword_10035878 = -20000;
    return 0;
  }
}

// ---- 10012200 sub_10012200
int __cdecl sub_10012200(int a1, int a2)
{
  int v3; // esi
  int v4; // edi
  int v5; // eax
  int *v6; // edx
  int v7; // ecx
  int v8; // eax
  int v9; // eax
  int v10; // ebp
  int v11; // eax
  int v12; // eax
  int v14; // [esp+14h] [ebp+4h]

  v3 = a1 - dword_10035868;
  v4 = *(int *)(dword_100358AC + 100);
  v5 = sub_10012850(a1, *(int *)(dword_100358AC + 92), a2);
  v6 = (int *)dword_100358AC;
  v14 = v5;
  if ( a1 > *(int *)(dword_100358AC + 120) )
  {
    v7 = dword_1003583C;
    if ( (dword_1003583C != 0
       || (v8 = sub_10012C90(dword_10035880 + 2 * (dword_10035868 >> dword_1003587C), v3 >> dword_1003587C),
           v6 = (int *)dword_100358AC,
           v7 = dword_1003583C,
           v8 >= 200))
      && 10 * v4 >= 8 * v3
      && 10 * v4 <= 12 * v3 )
    {
      v9 = dword_10035860;
      v10 = ++dword_1003588C;
      if ( dword_10035860 == 0 )
        v9 = v4;
      v11 = (v3 + v9) >> 1;
      dword_10035860 = v11;
      if ( 2 * v11 <= 3 * v6[8] )
      {
        if ( v10 > 3 )
        {
          dword_1003583C = v11;
          dword_1003585C = a1;
          if ( v6[4] == 1 && v10 > dword_100358A8 )
          {
            dword_100358A8 = v10;
            if ( dword_10035854 == 0 || v11 < dword_10035854 )
              dword_10035854 = v11;
          }
          if ( v10 > 20 )
          {
            dword_1003584C = (v11 + v6[7]) >> 1;
            dword_10035844 = (v11 + v6[8]) >> 1;
          }
        }
      }
      else
      {
        dword_10035860 = 0;
        dword_1003588C = 0;
        dword_1003583C = 0;
      }
    }
    else
    {
      if ( v7 != 0 && dword_1003585C - a1 > 5 * v7 )
      {
        dword_1003583C = 0;
        v12 = v6[15];
        dword_10035870 = dword_1003584C;
        dword_10035898 = v12;
        dword_10035884 = dword_10035844;
      }
      dword_1003588C = 0;
      dword_10035860 = 0;
    }
  }
  dword_10035850 = a1;
  v6[25] = v3;
  *(int *)(dword_100358AC + 68) = -10000;
  return v14;
}

// ---- 100123b0 sub_100123B0
int *sub_100123B0()
{
  int *result; // eax
  int v1; // ecx
  int v2; // ecx
  int v3; // ecx

  result = (int *)dword_100358AC;
  dword_10035870 = *(_DWORD *)(dword_100358AC + 44);
  dword_10035884 = *(_DWORD *)(dword_100358AC + 48);
  dword_1003584C = *(_DWORD *)(dword_100358AC + 36);
  dword_10035844 = *(_DWORD *)(dword_100358AC + 40);
  dword_1003583C = *(_DWORD *)(dword_100358AC + 52);
  dword_10035840 = *(_DWORD *)(dword_100358AC + 8);
  dword_1003588C = *(_DWORD *)(dword_100358AC + 56);
  dword_10035860 = *(_DWORD *)(dword_100358AC + 108);
  dword_10035898 = *(_DWORD *)(dword_100358AC + 64);
  dword_1003585C = *(_DWORD *)(dword_100358AC + 24);
  dword_10035850 = *(_DWORD *)(dword_100358AC + 104);
  v1 = *(_DWORD *)(dword_100358AC + 12);
  dword_100358A0 = 1;
  dword_10035878 = v1 != -5 ? v1 : 0;
  dword_1003587C = *(_DWORD *)dword_100358AC + 3;
  dword_10035864 = 1 << dword_1003587C;
  v2 = dword_10035854;
  if ( 2 * dword_10035854 > 3 * *(_DWORD *)(dword_100358AC + 32) )
  {
    v2 = 0;
    dword_10035854 = 0;
  }
  if ( *(_DWORD *)dword_100358AC == 7 )
  {
    dword_100358A8 = 0;
    dword_10035854 = 0;
  }
  else if ( *(_DWORD *)dword_100358AC == 5 )
  {
    *(_DWORD *)(dword_100358AC + 16) = v2 == 0;
    result = (int *)dword_100358AC;
  }
  v3 = *result;
  dword_10035874 = (int)LOWFN(sub_10001860);
  if ( v3 != 1 )
    dword_10035874 = (int)LOWFN(sub_10001930);
  return result;
}

// ---- 100124c0 sub_100124C0
int __cdecl sub_100124C0(int *a1, int a2)
{
  int v2; // ecx
  int result; // eax

  dword_10035870 = *(int *)(dword_100358AC + 28);
  dword_10035884 = *(int *)(dword_100358AC + 32);
  sub_10012580(a2);
  v2 = dword_100358AC;
  if ( dword_10035838 == *(int *)(dword_100358AC + 96) )
  {
    *a1 = 1;
    v2 = dword_100358AC;
  }
  dword_1003584C = dword_10035870;
  dword_10035844 = dword_10035884;
  dword_1003585C = dword_10035894;
  dword_1003583C = 0;
  dword_10035898 = *(int *)(v2 + 60);
  dword_10035850 = dword_10035894;
  dword_10035878 = 0;
  *(int *)(v2 + 112) = dword_10035894;
  *(int *)(dword_100358AC + 116) = dword_10035894;
  result = dword_100358AC;
  *(int *)(dword_100358AC + 68) = -10000;
  *(int *)(dword_100358AC + 120) = 0;
  *(int *)(dword_100358AC + 100) = -1;
  return result;
}

// ---- 10012580 sub_10012580
int __cdecl sub_10012580(int a1)
{
  int result; // eax
  int v2; // ecx

  result = *(int *)(dword_100358AC + 96);
  if ( dword_10035868 + dword_10035884 >= result )
  {
    result = result - dword_10035868 - a1 - 1;
    dword_10035884 = result;
    v2 = *(int *)(dword_100358AC + 76);
    if ( result >= v2 )
    {
      result >>= 1;
      if ( result < v2 )
        result = *(int *)(dword_100358AC + 76);
      if ( dword_10035870 > result )
        dword_10035870 = result;
    }
    else
    {
      dword_10035884 = *(int *)(dword_100358AC + 76);
      dword_10035870 = v2;
    }
  }
  return result;
}

// ---- 100125e0 sub_100125E0
int __cdecl sub_100125E0(int a1, int a2)
{
  int v2; // esi
  int *v3; // eax
  int v4; // ecx
  int v5; // eax
  int v7; // eax
  int v8; // ecx
  __int16 v9; // cx
  int v10; // ecx

  v2 = a1;
  if ( a2 != 1 )
    goto LABEL_24;
  v3 = (int *)dword_100358AC;
  if ( *(int *)(a1 + 4) > *(int *)(dword_100358AC + 96) )
  {
    do
    {
      v2 = *(int *)(v2 + 8);
      if ( v2 == 0 )
        goto LABEL_19;
      sub_10012770(*(int *)(v2 + 12));
      *(int *)(v2 + 12) = 0;
      v3 = (int *)dword_100358AC;
    }
    while ( *(int *)(v2 + 4) > *(int *)(dword_100358AC + 96) );
  }
  if ( *(_WORD *)(v2 + 2) == 0 )
  {
    if ( (int)v3[25] < 0 )
    {
      dword_100358A0 = 2;
      v4 = v3[28];
      if ( v4 == v3[29] )
      {
        dword_10035868 = v3[24] - v3[20];
        if ( dword_10035868 <= 0 )
        {
          dword_10035888 = -5;
          return -1;
        }
        v7 = sub_100118A0(v2, dword_10035868, 0, 0);
        v2 = sub_100118A0(v7, *(int *)(dword_100358AC + 96), 32256, 0);
      }
      else
      {
        v5 = sub_100118A0(v2, v4, 0, 0);
        v2 = sub_100118A0(v5, *(int *)(dword_100358AC + 116), 32256, 0);
      }
      goto LABEL_17;
    }
    v8 = *(int *)(v2 + 8);
    if ( v8 != 0 )
    {
      v2 = *(int *)(v2 + 8);
      v9 = *(_WORD *)(v8 + 2);
      if ( v9 == 32256 )
      {
        dword_1003585C = v3[6];
      }
      else if ( v9 != 0 )
      {
        sub_10012770(*(int *)(v2 + 12));
        *(int *)(v2 + 12) = 0;
LABEL_17:
        v3 = (int *)dword_100358AC;
      }
    }
  }
  if ( v2 == 0 )
  {
LABEL_19:
    dword_10035888 = -2;
    return -1;
  }
  ++v3[5];
  v10 = *(int *)(v2 + 4);
  *(_WORD *)(v2 + 2) = 32256;
  if ( v10 < *(int *)(dword_100358AC + 96) )
  {
    dword_100358A0 = 1;
    v2 = sub_100118A0(v2, *(int *)(dword_100358AC + 96), 0, 0);
    if ( v2 == 0 )
      return -1;
  }
  dword_10035894 = 0;
LABEL_24:
  *(int *)(dword_100358AC + 124) = v2;
  sub_10012790();
  return 1;
}

// ---- 10012770 sub_10012770
int __cdecl sub_10012770(int a1)
{
  *(int *)(a1 + 12) = dword_1003586C;
  dword_1003586C = a1;
  return a1;
}

// ---- 10012790 sub_10012790
int sub_10012790()
{
  int result; // eax

  *(int *)(dword_100358AC + 88) = dword_10035894;
  *(int *)(dword_100358AC + 44) = dword_10035870;
  *(int *)(dword_100358AC + 48) = dword_10035884;
  *(int *)(dword_100358AC + 36) = dword_1003584C;
  *(int *)(dword_100358AC + 40) = dword_10035844;
  *(int *)(dword_100358AC + 52) = dword_1003583C;
  *(int *)(dword_100358AC + 8) = dword_10035840;
  *(int *)(dword_100358AC + 56) = dword_1003588C;
  *(int *)(dword_100358AC + 108) = dword_10035860;
  *(int *)(dword_100358AC + 64) = dword_10035898;
  *(int *)(dword_100358AC + 24) = dword_1003585C;
  *(int *)(dword_100358AC + 104) = dword_10035850;
  result = dword_100358AC;
  *(int *)(dword_100358AC + 12) = dword_10035878;
  return result;
}

// ---- 10012850 sub_10012850
int __cdecl sub_10012850(int a1, int a2, int a3)
{
  int result; // eax

  result = 9830;
  if ( a1 < a2 + dword_10035844 )
    result = 8846;
  if ( a3 < 0 )
    return (820 * result) >> 10;
  return result;
}

// ---- 10012890 sub_10012890
int sub_10012890()
{
  int v0; // eax
  int v1; // ecx

  if ( dword_1003583C != 0 )
  {
    dword_10035870 = (13312 * dword_1003583C) >> 14;
    v0 = (19968 * dword_1003583C) >> 14;
  }
  else if ( dword_10035854 != 0 )
  {
    dword_10035870 = (57 * dword_10035854) >> 6;
    v0 = (71 * dword_10035854) >> 6;
  }
  else
  {
    dword_10035870 = dword_1003584C;
    v0 = dword_10035844;
  }
  dword_10035884 = v0;
  v1 = *(int *)(dword_100358AC + 96);
  if ( dword_10035868 + v0 > v1 )
    dword_10035884 = v1 - dword_10035858 - dword_10035868;
  sub_10011970(*(int *)(dword_100358AC + 72));
  return dword_10035884 + dword_10035868;
}

// ---- 10012940 sub_10012940
int __cdecl sub_10012940(int *a1, char a2)
{
  int v2; // ecx
  int v3; // eax
  int v4; // eax
  int v6; // eax
  int v7; // eax
  int *v8; // esi
  int v9; // eax

  v2 = dword_100358AC;
  if ( *(int *)(dword_100358AC + 100) < 0 )
  {
    v3 = *(int *)(dword_100358AC + 112);
    if ( v3 < *(int *)(dword_100358AC + 116) )
    {
      v4 = sub_100118A0(*a1, v3, 0, 0);
      *a1 = v4;
      if ( v4 == 0 )
        return dword_10035888;
      v6 = sub_100118A0(v4, *(int *)(dword_100358AC + 116), 32256, a2);
      *a1 = v6;
      if ( v6 == 0 )
        return dword_10035888;
      return -5;
    }
  }
  if ( dword_1003583C == 0
    || dword_10035878 == -20000
    || (v7 = *(int *)(dword_100358AC + 96), dword_10035870 + dword_10035868 >= v7) )
  {
    v7 = *(int *)(dword_100358AC + 96);
    if ( v7 - dword_10035868 < 14112 )
    {
      if ( *(int *)(dword_100358AC + 68) > 0 && *(int *)(dword_100358AC + 116) < v7 )
      {
        dword_10035868 = *(int *)(dword_100358AC + 112);
        if ( dword_10035850 >= dword_10035868 )
        {
          v8 = a1;
          if ( *(_WORD *)(*a1 + 2) == 0 )
            dword_100358A0 = 2;
        }
        else
        {
          v8 = a1;
          *a1 = sub_100118A0(*a1, dword_10035868, 0, 0);
          v2 = dword_100358AC;
        }
        *v8 = sub_100118A0(*v8, *(int *)(v2 + 116), 32256, a2);
        return -5;
      }
      return -5;
    }
  }
  v9 = v7 - dword_10035858 - dword_10035868;
  dword_10035844 = v9;
  dword_10035884 = v9;
  if ( v9 < dword_1003583C )
    return -5;
  if ( dword_10035870 >= v9 )
  {
    dword_10035870 = dword_1003583C - (dword_1003583C >> 4);
    dword_1003584C = dword_1003583C - (dword_1003583C >> 4);
  }
  return 0;
}

// ---- 10012ab0 sub_10012AB0
int *__cdecl sub_10012AB0(int a1, int a2)
{
  int *result; // eax
  int v3; // edx
  int v4; // edi
  int v5; // ecx
  int v6; // eax

  result = (int *)dword_100358AC;
  v3 = *(int *)(a1 + 4);
  dword_10035868 = v3;
  dword_10035894 = v3;
  if ( *(int *)(dword_100358AC + 100) <= 0 )
  {
    v4 = *(int *)(dword_100358AC + 112);
    if ( v4 == *(int *)(dword_100358AC + 116) )
    {
      v5 = *(int *)(dword_100358AC + 92);
      if ( v5 >= v4 )
      {
        if ( v5 != v3 )
          return result;
      }
      else
      {
        dword_10035894 = *(int *)(dword_100358AC + 92);
        *(int *)(dword_100358AC + 88) = v5;
        *(int *)(dword_100358AC + 112) = dword_10035894;
        *(int *)(dword_100358AC + 116) = dword_10035894;
        result = (int *)dword_100358AC;
      }
      v6 = sub_10001550(dword_10035880, dword_10035894, dword_10035838, &dword_10035840, dword_1003587C, *result);
      dword_10035868 = v6;
      if ( v6 == -1
        || v6 + *(int *)(dword_100358AC + 76) >= *(int *)(dword_100358AC + 96)
        || v6 > dword_10035894 + *(int *)(dword_100358AC + 32) )
      {
        v6 = dword_10035894;
        dword_10035868 = dword_10035894;
      }
      sub_100118A0(a1, v6, 0, 0);
      sub_10012580(a2);
      dword_1003584C = dword_10035870;
      dword_10035844 = dword_10035884;
      return (int *)dword_10035870;
    }
  }
  return result;
}

// ---- 10012bc0 sub_10012BC0
int __cdecl sub_10012BC0(int a1, int a2, int *a3, int a4)
{
  int result; // eax
  int v5; // esi
  int v6; // ecx

  result = -20000;
  if ( dword_1003583C != 0 )
  {
    dword_10035870 -= a4;
    v5 = a4 + a1;
    goto LABEL_10;
  }
  if ( dword_10035870 > dword_1003584C || dword_10035884 < dword_10035844 )
  {
    dword_10035870 = dword_1003584C;
    dword_10035884 = dword_10035844;
    v5 = dword_10035868 + dword_10035844;
LABEL_10:
    if ( v5 > dword_10035838 )
      return -15002;
    sub_10011970(*(int *)(dword_100358AC + 72));
    return sub_10011B70(v5, a2, a3);
  }
  if ( *(int *)dword_100358AC == 7 )
  {
    v6 = dword_10035870 + a1;
    if ( dword_10035870 + a1 < dword_10035838 && v6 < *(int *)(dword_100358AC + 96) )
      return sub_10011B70(v6, a2, a3);
  }
  return result;
}

// ---- 10012c90 sub_10012C90
int __cdecl sub_10012C90(__int16 *a1, int a2)
{
  __int16 *v2; // edx
  unsigned int v3; // eax
  int i; // esi
  int v5; // ecx

  v2 = a1;
  v3 = 0;
  if ( a1 == nullptr || a2 == 0 )
    return 0;
  if ( a2 > 0 )
  {
    for ( i = a2; i != 0; --i )
    {
      v5 = *v2;
      if ( *v2 < 0 )
        v5 = -v5;
      v3 += v5;
      ++v2;
    }
  }
  return v3 / a2;
}

// ---- 10012cd0 sub_10012CD0
int sub_10012CD0()
{
  int result; // eax

  if ( *(int *)(dword_1003586C + 12) != 0 )
    return 1;
  if ( byte_100358B0 != 0 )
  {
    dword_10035888 = -4;
    return 0;
  }
  result = sub_10012D10();
  if ( result != 0 )
    return 1;
  dword_10035888 = -1;
  return result;
}

// ---- 10012d10 sub_10012D10
int sub_10012D10()
{
  int v0; // eax
  int v1; // edi
  int v3; // edx
  int v4; // esi
  int *v5; // eax
  int i; // eax
  int *v7; // eax

  v0 = sub_100059E0(16 * dword_10035890);
  v1 = v0;
  if ( v0 == 0 )
    return 0;
  v3 = dword_10035890;
  if ( dword_10035890 > 0 )
  {
    do
    {
      *(_BYTE *)(v0 + 1) = 0;
      *(_WORD *)(v0 + 2) = 0;
      *(int *)(v0 + 4) = 0;
      *(int *)(v0 + 8) = 0;
      *(int *)(v0 + 12) = v0 + 16;
      --v3;
      v0 += 16;
    }
    while ( v3 != 0 );
  }
  *(int *)(v0 - 4) = 0;
  v4 = dword_10035834;
  if ( dword_10035834 != 0 )
  {
    for ( i = *(int *)(dword_10035834 + 4); i != 0; i = *(int *)(i + 4) )
      v4 = i;
    v7 = (int *)sub_100059E0(8);
    *(int *)(v4 + 4) = v7;
    if ( v7 != nullptr )
    {
      if ( dword_1003586C != 0 )
      {
        *(int *)(dword_1003586C + 12) = v1;
        *(int *)(v1 + 8) = dword_1003586C;
      }
      *v7 = v1;
      v7[1] = 0;
      return 1;
    }
    else
    {
      return 0;
    }
  }
  else
  {
    v5 = (int *)sub_100059E0(8);
    dword_10035834 = (int)v5;
    if ( v5 != nullptr )
    {
      dword_1003586C = v1;
      *v5 = v1;
      v5[1] = 0;
      return 1;
    }
    else
    {
      return 0;
    }
  }
}

// ---- 10012de0 PolConstruct
int __cdecl PolConstruct(int a1, int a2, int a3)
{
  int v3; // eax

  if ( a3 < 1 || a3 > 2 )
    return -4;
  v3 = sub_100059E0(25192);
  dword_100358B4 = v3;
  if ( v3 == 0 )
    return -1;
  *(int *)(v3 + 44) = a1;
  *(int *)dword_100358B4 = a2;
  *(int *)(dword_100358B4 + 36) = a3;
  *(int *)(dword_100358B4 + 40) = 1;
  sub_10012FD0(dword_100358B4);
  *(int *)(dword_100358B4 + 4) = sub_10013070(dword_100358B4, a1);
  sub_100130C0(dword_100358B4);
  return 1;
}

// ---- 10012e80 PolDestruct
int (__cdecl *PolDestruct())(int)
{
  int (__cdecl *result)(int); // eax

  result = (int (__cdecl *)(int))dword_100358B4;
  if ( dword_100358B4 != 0 )
  {
    result = sub_10005A20(dword_100358B4);
    dword_100358B4 = 0;
  }
  return result;
}

// ---- 10012ea0 PolGetTotalSamples
int PolGetTotalSamples()
{
  return *(_DWORD *)(dword_100358B4 + 4) >> 1;
}

// ---- 10012eb0 sub_10012EB0
int __cdecl sub_10012EB0(int a1)
{
  int v1; // edi
  int v2; // edx
  int v3; // eax
  int v4; // esi

  v1 = (((a1 - 1) | 0x1FF) + 1) >> 2;
  v2 = ((a1 - 1) | 0x1FF) + 193;
  v3 = 1;
  v4 = 3 * v1;
  do
    v2 += (v4 >> ++v3) + 192;
  while ( v3 <= 4 );
  return (v4 >> 5) + ((v1 + 192) >> 1) + v2 + 192;
}

// ---- 10012f00 PolGetBandAdrs
int __cdecl PolGetBandAdrs(int a1)
{
  if ( a1 > 6 )
    return 0;
  if ( a1 == 0 )
    return *(int *)(dword_100358B4 + 48);
  if ( a1 == 1 )
    return *(int *)(dword_100358B4 + 72);
  return *(int *)(dword_100358B4 + 4 * a1 + 44);
}

// ---- 10012f40 PolPadZero
int PolPadZero()
{
  int result; // eax
  int v1; // esi
  int i; // edi

  result = sub_100059E0(2048);
  v1 = result;
  if ( result != 0 )
  {
    memset((void *)result, 0, 0x800u);
    for ( i = 24; i != 0; --i )
    {
      *(int *)(dword_100358B4 + 76) = v1;
      PolDivide(512);
    }
    sub_10005A20(v1);
    return 1;
  }
  return result;
}

// ---- 10012f90 PolDivide
int __cdecl PolDivide(int a1)
{
  if ( *(int *)(dword_100358B4 + 36) == 1 )
    sub_10013240(dword_100358B4, a1);
  else
    sub_10013320(dword_100358B4, 2 * a1);
  return 1;
}

// ---- 10012fd0 sub_10012FD0
int __cdecl sub_10012FD0(_DWORD *a1)
{
  _DWORD *v1; // esi
  unsigned int v2; // edx
  int result; // eax
  _DWORD *v4; // esi
  unsigned int v5; // ebx
  unsigned int v6; // edx

  if ( a1[10] != 0 )
  {
    v4 = a1 + 3;
    v5 = (((*a1 - 1) | 0x1FFu) + 1) >> 2;
    a1[2] = ((*a1 - 1) | 0x1FF) + 193;
    v6 = 3 * v5;
    for ( result = 1; result <= 4; *(v4 - 1) = (v6 >> result) + 192 )
    {
      ++result;
      ++v4;
    }
    a1[7] = (v6 >> 5) + 192;
    a1[8] = v5 + 192;
  }
  else
  {
    v1 = a1 + 3;
    v2 = ((*a1 - 1) | 0x3F) + 1;
    a1[2] = ((*a1 - 1) | 0x3F) + 193;
    for ( result = 1; result <= 5; *(v1 - 1) = (v2 >> result) + 192 )
    {
      ++result;
      ++v1;
    }
    a1[8] = 0;
  }
  return result;
}

// ---- 10013070 sub_10013070
int __cdecl sub_10013070(int *a1, int a2)
{
  int v2; // eax
  int *v3; // edx
  int i; // edi
  int v5; // edx
  int v6; // eax

  v2 = a1[9] * a1[2];
  a1[12] = a2;
  v3 = a1 + 3;
  for ( i = 5; i != 0; --i )
  {
    v3[10] = a2 + 2 * v2;
    v2 += a1[9] * *v3++;
  }
  v5 = 2 * v2;
  a1[18] = 2 * v2 + a2;
  v6 = a1[8];
  LOBYTE(v6) = v6 & 0xFE;
  return v5 + a1[9] * v6;
}

// ---- 100130c0 sub_100130C0
int *__cdecl sub_100130C0(_DWORD *a1)
{
  int *result; // eax
  int v2; // esi
  int v3; // ecx
  _WORD *v4; // edx
  _DWORD *v5; // ebp
  int *v6; // esi
  int *v7; // ecx
  int v8; // ebx
  int v9; // edx
  _WORD *v10; // edi
  int v11; // edi
  int v12; // ebx
  int v13; // ecx
  int v14; // edx
  int v15; // ecx
  int v16; // edx
  int *v17; // ecx
  int i; // esi
  int v19; // ebp
  _DWORD *v20; // edx
  int j; // ebp
  int k; // esi
  void *v23; // edi
  _DWORD *v24; // [esp+14h] [ebp+4h]

  result = a1;
  v2 = 0;
  a1[19] = a1[11];
  v3 = 80 * a1[9];
  a1[43] = v3;
  a1[42] = v3;
  a1[41] = v3;
  a1[40] = v3;
  a1[39] = v3;
  v4 = a1 + 44;
  if ( v3 > 0 )
  {
    do
    {
      *v4++ = 0;
      ++v2;
    }
    while ( v2 < a1[39] );
  }
  v5 = &unk_1001E590;
  a1[25] = a1[12];
  v6 = a1 + 13;
  a1[26] = a1[12] + 2 * a1[9] * a1[2];
  v24 = a1 + 28;
  v7 = result + 559;
  do
  {
    v8 = 0;
    v9 = result[9] * *v5;
    v7[1] = v9;
    *v7 = v9;
    *(v7 - 1) = v9;
    *(v7 - 2) = v9;
    *(v7 - 3) = v9;
    v10 = v7 + 2;
    if ( v9 > 0 )
    {
      do
      {
        *v10++ = 0;
        ++v8;
      }
      while ( v8 < *(v7 - 3) );
    }
    ++v5;
    v7 += 517;
    *(v24 - 1) = *v6;
    v11 = result[9] * *(v6 - 10);
    v12 = *v6++;
    v24 += 2;
    *(v24 - 2) = v12 + 2 * v11;
  }
  while ( (int)v5 <= (int)&dword_1001E5A0 );
  if ( result[10] != 0 )
  {
    v13 = result[18];
    v14 = result[9] * ((unsigned int)result[8] >> 1);
    result[37] = v13;
    result[20] = 0;
    v15 = v13 + 2 * v14;
    v16 = result[556];
    result[38] = v15;
    result[24] = v16;
    result[21] = 0;
    result[22] = 0;
    result[23] = 0;
    v17 = result + 13;
    for ( i = 5; i != 0; --i )
    {
      v19 = *v17++;
      *(v17 - 1) = 48 * result[9] + v19;
    }
    v20 = result + 3666;
    for ( j = 5; j != 0; --j )
    {
      for ( k = 2; k != 0; --k )
      {
        result = nullptr;
        *(v20 - 8) = 0;
        memset(v20 - 7, 0, 0x18u);
        v23 = v20;
        v20 += 264;
        memset(v23, 0, 0x400u);
      }
    }
  }
  return result;
}

// ---- 10013240 sub_10013240
int __cdecl sub_10013240(int a1, int a2)
{
  char frame_[8] __attribute__((aligned(8)));
#define v8 (*(int *)(frame_ + 4))
  int result; // eax
  int v4; // eax
  int v5; // esi
  int v6; // ebp
  bool v7; // zf

  int v9; // [esp+8h] [ebp+4h]

  for ( result = a2; a2 != 0; result = a2 )
  {
    sub_10013400(a1, &a2);
    sub_100134F0(a1);
    sub_10014090(a1);
    v4 = sub_100137C0(a1);
    sub_10014290(a1 + 156, a1 + 100, 4 * v4);
    v5 = a1 + 2224;
    v9 = a1 + 14632;
    v6 = a1 + 108;
    v8 = 4;
    do
    {
      sub_10013B30(v5, v5 + 2068);
      sub_10013E30(v5, v5 + 2068);
      sub_100142E0(v5, v9, v6);
      v6 += 8;
      v7 = v8 == 1;
      v9 += 2112;
      v5 += 2068;
      --v8;
    }
    while ( !v7 );
    sub_10014070(a1 + 10496);
    sub_100143C0(a1 + 10496, a1 + 23080, a1 + 140);
  }
  return result;
}
#undef v8


// ---- 10013320 sub_10013320
int __cdecl sub_10013320(int a1, int a2)
{
  char frame_[8] __attribute__((aligned(8)));
#define v8 (*(int *)(frame_ + 4))
  int result; // eax
  int v4; // eax
  int v5; // esi
  int v6; // ebp
  bool v7; // zf

  int v9; // [esp+8h] [ebp+4h]

  for ( result = a2; a2 != 0; result = a2 )
  {
    sub_10013400(a1, &a2);
    sub_10013620(a1);
    sub_10014140(a1);
    v4 = sub_10013910(a1);
    sub_10014290(a1 + 156, a1 + 100, 4 * v4);
    v5 = a1 + 2224;
    v9 = a1 + 14632;
    v6 = a1 + 108;
    v8 = 4;
    do
    {
      sub_10013C50(v5, v5 + 2068);
      sub_10013F20(v5, v5 + 2068);
      sub_10014340(v5, v9, v6);
      v6 += 8;
      v7 = v8 == 1;
      v9 += 2112;
      v5 += 2068;
      --v8;
    }
    while ( !v7 );
    sub_10014070(a1 + 10496);
    sub_10014420(a1 + 10496, a1 + 23080, a1 + 140);
  }
  return result;
}
#undef v8


// ---- 10013400 sub_10013400
int __cdecl sub_10013400(int *a1, int *a2)
{
  int *v2; // esi
  int result; // eax
  int *v4; // ebx
  __int16 *v5; // ecx
  _WORD *v6; // edx
  int i; // ebx
  __int16 v8; // bp

  v2 = a1 + 39;
  result = 1024 - a1[39];
  if ( result > 0 || (result = sub_10013480(a1 + 39, 160 * a1[9])) > 0 )
  {
    v4 = a2;
    if ( *a2 < result )
      result = *a2;
    v5 = (__int16 *)a1[19];
    v6 = (_WORD *)v2 + *v2 + 10;
    if ( result > 0 )
    {
      for ( i = result; i != 0; --i )
      {
        v8 = *v5++;
        *v6++ = v8;
      }
      v4 = a2;
    }
    a1[19] = v5;
    *v2 += result;
    *v4 -= result;
  }
  return result;
}

// ---- 10013480 sub_10013480
int __cdecl sub_10013480(int *a1, int a2)
{
  int v2; // esi
  int v3; // edi
  int result; // eax
  int v5; // ebx
  int v6; // esi
  _WORD *v7; // ecx
  int v8; // esi
  int v9; // esi
  int v10; // ebx
  int v11; // edi
  int v12; // ecx

  v2 = a2;
  v3 = a1[4];
  result = *a1 - a2;
  if ( v3 < result )
  {
    result = a1[4];
    v2 = *a1 - v3;
  }
  v5 = v2;
  v6 = v2 - 1;
  v7 = (_WORD *)a1 + result + 10;
  if ( v5 > 0 )
  {
    v8 = v6 + 1;
    do
    {
      v7[-result] = *v7;
      ++v7;
      --v8;
    }
    while ( v8 != 0 );
  }
  v9 = a1[3];
  v10 = a1[1];
  v11 = a1[2] - result;
  *a1 -= result;
  v12 = a1[4];
  a1[2] = v11;
  a1[3] = v9 - result;
  a1[1] = v10 - result;
  a1[4] = v12 - result;
  return result;
}

// ---- 100134f0 sub_100134F0
void __cdecl sub_100134F0(int *a1)
{
  char frame_[16] __attribute__((aligned(8)));
#define v16 (*(int *)(frame_ + 0))
#define v17 (*(int *)(frame_ + 4))
  int *v2; // ebx
  int v3; // edi
  int v4; // eax
  int v5; // eax
  int v6; // edi
  int v7; // ecx
  int v8; // eax
  double v9; // st7
  __int16 *v10; // edx
  double *v11; // ecx
  __int16 *v12; // eax
  double v13; // st7
  bool v14; // zf
  _WORD *v15; // [esp+10h] [ebp-14h]


  int *v18; // [esp+20h] [ebp-4h]
  int v19; // [esp+28h] [ebp+4h]

  v2 = a1 + 556;
  v18 = a1 + 556;
  v3 = (a1[39] - a1[41] - 80) >> 2;
  if ( v3 > 0 )
  {
    v4 = 1024 - *v2;
    v19 = v4;
    if ( v4 > 0 || (v4 = sub_10013480(v2, 84), v19 = v4, a1[24] -= v4, v4 > 0) )
    {
      if ( v3 < v4 )
      {
        v4 = v3;
        v19 = v3;
      }
      v15 = (_WORD *)v2 + *v2 + 10;
      if ( v4 > 0 )
      {
        v16 = v4;
        do
        {
          v5 = a1[41];
          v6 = 80;
          v7 = *((__int16 *)a1 + v5 + 88);
          v8 = (int)a1 + 2 * v5 + 176;
          v9 = (double)v7;
          v10 = (__int16 *)(v8 - 2);
          v11 = (double *)&unk_1001DB68;
          v12 = (__int16 *)(v8 + 2);
          v13 = v9 * 0.16666667;
          do
          {
            ++v11;
            v17 = *v12++ + *v10--;
            --v6;
            v13 = v13 + (double)v17 * *(v11 - 1);
          }
          while ( v6 != 0 );
          *v15++ = sub_10014A60(v13);
          v14 = v16 == 1;
          a1[41] += 4;
          --v16;
        }
        while ( !v14 );
        v2 = v18;
        v4 = v19;
      }
      *v2 += v4;
    }
  }
}
#undef v16
#undef v17


// ---- 10013620 sub_10013620
char __cdecl sub_10013620(int *a1)
{
  char frame_[40] __attribute__((aligned(8)));
#define v20 (*(int *)(frame_ + 0))
#define v22 (*(int *)(frame_ + 12))
#define v23 (*(int *)(frame_ + 16))
#define v24 (*(int *)(frame_ + 28))
  int v1; // eax
  int *v2; // ebx
  int v3; // edi
  int v4; // eax
  int v5; // edi
  int v6; // eax
  double v7; // st7
  int v8; // edi
  __int16 *v9; // ecx
  double v10; // st7
  double *v11; // edx
  __int16 *v12; // eax
  double v13; // st6
  double v14; // st5
  int v15; // edi
  __int16 *v16; // eax
  __int16 *v17; // ecx
  bool v18; // zf

  _WORD *v21; // [esp+18h] [ebp-20h]




  v1 = a1[41];
  v2 = a1 + 556;
  v3 = (a1[39] - v1 - 160) >> 2;
  if ( v3 > 0 )
  {
    v1 = 1024 - *v2;
    if ( v1 > 0 || (v1 = sub_10013480(a1 + 556, 168), a1[24] -= v1, v1 > 0) )
    {
      if ( v3 < v1 )
        v1 = v3;
      LOBYTE(v1) = v1 & 0xFE;
      v24 = v1;
      v21 = (_WORD *)v2 + *v2 + 10;
      if ( v1 >> 1 > 0 )
      {
        v22 = v1 >> 1;
        do
        {
          v4 = a1[41];
          v5 = *((__int16 *)a1 + v4 + 88);
          v6 = (int)a1 + 2 * v4 + 176;
          v7 = (double)v5;
          v8 = *(__int16 *)(v6 + 2);
          v9 = (__int16 *)(v6 - 4);
          v10 = v7 * 0.16666667;
          v11 = (double *)&unk_1001DB68;
          v12 = (__int16 *)(v6 + 4);
          v20 = 80;
          v13 = (double)v8 * 0.16666667;
          do
          {
            v14 = *v11;
            v15 = *v12 + *v9;
            v16 = v12 + 1;
            v17 = v9 + 1;
            v10 = v10 + (double)v15 * v14;
            ++v11;
            v23 = *v16 + *v17;
            v12 = v16 + 1;
            v9 = v17 - 3;
            v18 = v20-- == 1;
            v13 = v13 + (double)v23 * v14;
          }
          while ( !v18 );
          *v21 = sub_10014A60(v10);
          v21[1] = sub_10014A60(v13);
          v18 = v22 == 1;
          v21 += 2;
          a1[41] += 8;
          --v22;
        }
        while ( !v18 );
        v2 = a1 + 556;
        v1 = v24;
      }
      *v2 += v1;
    }
  }
  return v1;
}
#undef v20
#undef v22
#undef v23
#undef v24


// ---- 100137c0 sub_100137C0
int __cdecl sub_100137C0(int *a1)
{
  char frame_[56] __attribute__((aligned(8)));
#define v19 (*(int *)(frame_ + 4))
#define v20 (*(int *)(frame_ + 20))
#define v21 (*(double *)(frame_ + 24))
  int v1; // edx
  int result; // eax
  int v3; // edi
  _WORD *v4; // esi
  double v5; // st7
  double v6; // st6
  double v7; // st5
  __int16 *v8; // edi
  int *v9; // eax
  int i; // ecx
  unsigned int v11; // edx
  double v12; // st4
  double v13; // st3
  unsigned int v14; // ebx
  int *v15; // eax
  unsigned int v16; // edx
  unsigned int v17; // ebx
  _WORD *v18; // esi




  v1 = a1[557];
  result = a1[556] - v1 - 26;
  v20 = result;
  if ( result > 0 )
  {
    v3 = (int)a1 + 2 * v1 + 2244;
    v19 = a1[556] - v1 - 26;
    v4 = (_WORD *)a1 + a1[42] + 88;
    do
    {
      v5 = 0.0;
      v6 = 0.0;
      v7 = 0.0;
      v8 = (__int16 *)(v3 - 18);
      v9 = &unk_1001DED0;
      for ( i = 20; i != 0; --i )
      {
        v11 = v9[2];
        v12 = (double)*v8;
        v13 = *(double *)v9;
        v14 = v9[3];
        v15 = v9 + 2;
        v21 = COERCE_DOUBLE(__PAIR64__(v14, v11));
        v16 = v15[2];
        v17 = v15[3];
        v7 = v7 + v13 * v12;
        ++v8;
        v9 = v15 + 4;
        v6 = v6 + v21 * v12;
        v5 = v5 + COERCE_DOUBLE(__PAIR64__(v17, v16)) * v12;
      }
      *v4 -= *(v8 - 11);
      v3 = (int)(v8 - 10);
      v18 = v4 + 1;
      *v18++ -= sub_10014A60(v5);
      *v18++ -= sub_10014A60(v6);
      *v18 -= sub_10014A60(v7);
      v4 = v18 + 1;
      --v19;
    }
    while ( v19 != 0 );
    a1[42] += 4 * v20;
    a1[557] += v20;
    return v20;
  }
  return result;
}
#undef v19
#undef v20
#undef v21


// ---- 10013910 sub_10013910
int __cdecl sub_10013910(int *a1)
{
  char frame_[88] __attribute__((aligned(8)));
#define i (*(int *)(frame_ + 4))
#define v28 (*(double *)(frame_ + 8))
#define v29 (*(int *)(frame_ + 20))
#define v30 (*(double *)(frame_ + 24))
#define v31 (*(double *)(frame_ + 32))
  int *v1; // ecx
  int v2; // edx
  int result; // eax
  int v4; // edi
  int v5; // eax
  _WORD *v6; // esi
  double v7; // st7
  double v8; // st6
  double v9; // st5
  double v10; // st4
  double v11; // st3
  double v12; // st2
  __int16 *v13; // edi
  double *v14; // eax
  int v15; // ecx
  int v16; // edx
  __int16 *v17; // edi
  double v18; // st1
  unsigned int v19; // edx
  unsigned int v20; // ebx
  int *v21; // eax
  unsigned int v22; // edx
  unsigned int v23; // ebx
  __int16 v24; // ax
  __int16 *v25; // edi
  _WORD *v26; // esi






  v1 = a1;
  v2 = a1[557];
  result = a1[556] - v2 - 52;
  if ( result > 0 )
  {
    v4 = (int)a1 + 2 * v2 + 2244;
    v5 = result >> 1;
    v6 = (_WORD *)a1 + a1[42] + 88;
    v29 = v5;
    if ( v5 > 0 )
    {
      for ( i = v5; i != 0; --i )
      {
        v7 = 0.0;
        v8 = 0.0;
        v9 = 0.0;
        v10 = 0.0;
        v11 = 0.0;
        v12 = 0.0;
        v13 = (__int16 *)(v4 - 36);
        v14 = (double *)&unk_1001DED0;
        v15 = 20;
        do
        {
          v16 = *v13;
          v17 = v13 + 1;
          v18 = (double)v16;
          v30 = *v14;
          v19 = *((int *)v14 + 2);
          v28 = (double)*v17;
          v20 = *((int *)v14 + 3);
          v21 = v14 + 1;
          v31 = COERCE_DOUBLE(__PAIR64__(v20, v19));
          v9 = v9 + v30 * v18;
          v22 = v21[2];
          v23 = v21[3];
          v12 = v12 + v30 * v28;
          v13 = v17 + 1;
          v14 = (double *)(v21 + 4);
          --v15;
          v8 = v8 + v31 * v18;
          v11 = v11 + v31 * v28;
          v7 = v7 + COERCE_DOUBLE(__PAIR64__(v23, v22)) * v18;
          v10 = v10 + COERCE_DOUBLE(__PAIR64__(v23, v22)) * v28;
        }
        while ( v15 != 0 );
        v24 = *(v13 - 22);
        v25 = v13 - 22;
        *v6 -= v24;
        v6[1] -= v25[1];
        v4 = (int)(v25 + 2);
        v26 = v6 + 2;
        *v26++ -= sub_10014A60(v7);
        *v26++ -= sub_10014A60(v10);
        *v26++ -= sub_10014A60(v8);
        *v26++ -= sub_10014A60(v11);
        *v26++ -= sub_10014A60(v9);
        *v26 -= sub_10014A60(v12);
        v6 = v26 + 1;
      }
      v5 = v29;
      v1 = a1;
    }
    v1[42] += 8 * v5;
    v1[557] += 2 * v5;
    return 2 * v5;
  }
  return result;
}
#undef i
#undef v28
#undef v29
#undef v30
#undef v31


// ---- 10013b30 sub_10013B30
void __cdecl sub_10013B30(int *a1, int *a2)
{
  char frame_[16] __attribute__((aligned(8)));
#define v17 (*(int *)(frame_ + 4))
#define v18 (*(int *)(frame_ + 8))
#define v19 (*(int *)(frame_ + 8))
  int *v2; // ebp
  int v3; // esi
  int *v4; // ebx
  int v5; // edi
  __int16 *v6; // esi
  __int16 *v7; // ecx
  double *v8; // eax
  __int16 *v9; // esi
  int v10; // edx
  double v11; // st7
  int v12; // ebx
  __int16 *v13; // esi
  double v14; // st6
  bool v15; // zf
  _WORD *v16; // [esp+10h] [ebp-10h]




  v2 = a1;
  v3 = (*a1 - a1[2] - 42) >> 1;
  if ( v3 > 0 )
  {
    v4 = a2;
    v5 = 1024 - *a2;
    if ( v5 > 0 || (v5 = sub_10013480(a2, 84)) > 0 )
    {
      if ( v3 < v5 )
        v5 = v3;
      v6 = (__int16 *)a1 + a1[2] + 10;
      v16 = (_WORD *)a2 + *a2 + 10;
      if ( v5 > 0 )
      {
        v17 = v5;
        do
        {
          v18 = *v6;
          v7 = v6 - 1;
          v8 = (double *)&unk_1001DDF0;
          v9 = v6 + 1;
          v10 = 14;
          v11 = (double)v18 * 0.33333333;
          do
          {
            v12 = *v7 + *v9;
            v13 = v9 + 1;
            v14 = (double)v12 * *v8;
            v19 = *(v7 - 1) + *v13;
            v8 += 2;
            v7 -= 3;
            v9 = v13 + 2;
            --v10;
            v11 = v11 + v14 + (double)v19 * *(v8 - 1);
          }
          while ( v10 != 0 );
          v6 = v9 - 41;
          *v16 = sub_10014A60(v11);
          v15 = v17 == 1;
          ++v16;
          --v17;
        }
        while ( !v15 );
        v2 = a1;
        v4 = a2;
      }
      v2[2] += 2 * v5;
      *v4 += v5;
    }
  }
}
#undef v17
#undef v18
#undef v19


// ---- 10013c50 sub_10013C50
void __cdecl sub_10013C50(int *a1, int *a2)
{
  char frame_[40] __attribute__((aligned(8)));
#define v25 (*(int *)(frame_ + 4))
#define v26 (*(int *)(frame_ + 8))
#define v27 (*(int *)(frame_ + 20))
#define v28 (*(double *)(frame_ + 24))
#define v29 (*(double *)(frame_ + 32))
#define v30 (*(double *)(frame_ + 32))
  int *v2; // ebx
  int v3; // esi
  int *v4; // edi
  int v5; // eax
  int v6; // eax
  __int16 *v7; // esi
  __int16 *v8; // eax
  int v9; // edx
  __int16 *v10; // esi
  double v11; // st7
  double *v12; // ecx
  __int16 *v13; // esi
  int v14; // edx
  int v15; // edi
  __int16 *v16; // esi
  double v17; // st6
  int v18; // edi
  double v19; // st7
  __int16 *v20; // eax
  int v21; // ebx
  int v22; // edi
  bool v23; // zf
  _WORD *v24; // [esp+10h] [ebp-28h]







  v2 = a1;
  v3 = (*a1 - a1[2] - 84) >> 1;
  if ( v3 > 0 )
  {
    v4 = a2;
    v5 = 1024 - *a2;
    if ( v5 > 0 || (v5 = sub_10013480(a2, 168)) > 0 )
    {
      if ( v3 < v5 )
        v5 = v3;
      v6 = v5 >> 1;
      v7 = (__int16 *)a1 + a1[2] + 10;
      v27 = v6;
      v24 = (_WORD *)a2 + *a2 + 10;
      if ( v6 > 0 )
      {
        v25 = v6;
        do
        {
          v8 = v7 - 2;
          v9 = *v7;
          v10 = v7 + 1;
          v26 = *v10;
          v11 = (double)v9 * 0.33333333;
          v12 = (double *)&unk_1001DDF0;
          v13 = v10 + 1;
          v14 = 14;
          v29 = (double)v26 * 0.33333333;
          do
          {
            v15 = *v8 + *v13;
            v16 = v13 + 1;
            v17 = (double)v15;
            v18 = v8[1] + *v16;
            v19 = v11 + v17 * *v12;
            v20 = v8 - 2;
            v16 += 2;
            v28 = v12[1];
            v21 = *v20;
            v30 = (double)v18 * *v12 + v29;
            ++v20;
            v12 += 2;
            v11 = v19 + (double)(v21 + *(v16 - 1)) * v28;
            v22 = *v20 + *v16;
            v8 = v20 - 5;
            v13 = v16 + 3;
            --v14;
            v29 = (double)v22 * v28 + v30;
          }
          while ( v14 != 0 );
          *v24 = sub_10014A60(v11);
          v24[1] = sub_10014A60(v29);
          v7 = v13 - 82;
          v23 = v25 == 1;
          v24 += 2;
          --v25;
        }
        while ( !v23 );
        v6 = v27;
        v4 = a2;
        v2 = a1;
      }
      v2[2] += 4 * v6;
      *v4 += 2 * v6;
    }
  }
}
#undef v25
#undef v26
#undef v27
#undef v28
#undef v29
#undef v30


// ---- 10013e30 sub_10013E30
int __cdecl sub_10013E30(int a1, int *a2)
{
  char frame_[16] __attribute__((aligned(8)));
#define i (*(int *)(frame_ + 0))
#define v16 (*(int *)(frame_ + 4))
#define v17 (*(int *)(frame_ + 8))
  int *v2; // ebx
  int v3; // ebp
  int result; // eax
  int v5; // edx
  int v6; // esi
  _WORD *v7; // edi
  __int16 *v8; // esi
  __int16 *v9; // ecx
  __int16 *v10; // esi
  double v11; // st7
  double *v12; // eax
  _WORD *v13; // edi
  int j; // edx




  v2 = a2;
  v3 = a2[1];
  if ( *a2 - v3 - 10 <= 0 )
    return *a2 - v3 - 10;
  v5 = a1;
  v6 = *(int *)(a1 + 12);
  result = (*(int *)(a1 + 8) - v6 - 42) >> 1;
  if ( result > 0 )
  {
    if ( *a2 - v3 - 10 < result )
      result = *a2 - v3 - 10;
    v7 = (_WORD *)(a1 + 2 * v6 + 20);
    v16 = result;
    v8 = (__int16 *)a2 + v3 + 10;
    if ( result > 0 )
    {
      for ( i = result; i != 0; --i )
      {
        v9 = v8;
        *v7 -= *v8;
        v10 = v8 + 1;
        v11 = 0.0;
        v12 = (double *)&unk_1001E0B0;
        v13 = v7 + 1;
        for ( j = 10; j != 0; --j )
        {
          ++v12;
          v17 = *v9-- + *v10++;
          v11 = v11 + (double)v17 * *(v12 - 1);
        }
        *v13 -= sub_10014A60(v11);
        v7 = v13 + 1;
        v8 = v10 - 10;
      }
      v2 = a2;
      v5 = a1;
      result = v16;
    }
    *(int *)(v5 + 12) += 2 * result;
    v2[1] += result;
  }
  return result;
}
#undef i
#undef v16
#undef v17


// ---- 10013f20 sub_10013F20
int __cdecl sub_10013F20(int a1, int *a2)
{
  char frame_[32] __attribute__((aligned(8)));
#define v21 (*(int *)(frame_ + 0))
#define i (*(int *)(frame_ + 12))
#define v23 (*(int *)(frame_ + 16))
#define v24 (*(int *)(frame_ + 28))
  int *v2; // ebx
  int v3; // esi
  int result; // eax
  int v5; // edx
  int v6; // edi
  int v7; // eax
  _WORD *v8; // edi
  __int16 *v9; // esi
  __int16 *v10; // eax
  double v11; // st7
  double v12; // st6
  __int16 *v13; // esi
  double *v14; // ecx
  _WORD *v15; // edi
  double v16; // st5
  int v17; // edx
  __int16 *v18; // esi
  bool v19; // zf
  _WORD *v20; // edi





  v2 = a2;
  v3 = a2[1];
  if ( *a2 - v3 - 20 <= 0 )
    return *a2 - v3 - 20;
  v5 = a1;
  v6 = *(int *)(a1 + 12);
  result = (*(int *)(a1 + 8) - v6 - 84) >> 1;
  if ( result > 0 )
  {
    if ( *a2 - v3 - 20 < result )
      result = *a2 - v3 - 20;
    v7 = result >> 1;
    v8 = (_WORD *)(a1 + 2 * v6 + 20);
    v9 = (__int16 *)a2 + v3 + 10;
    v24 = v7;
    if ( v7 > 0 )
    {
      for ( i = v7; i != 0; --i )
      {
        v10 = v9;
        *v8 -= *v9;
        v11 = 0.0;
        v8[1] -= v9[1];
        v12 = 0.0;
        v13 = v9 + 2;
        v14 = (double *)&unk_1001E0B0;
        v15 = v8 + 2;
        v21 = 10;
        do
        {
          v16 = *v14;
          v17 = *v10 + *v13;
          v18 = v13 + 1;
          ++v14;
          v23 = v10[1] + *v18;
          v12 = v12 + (double)v17 * v16;
          v13 = v18 + 1;
          v10 -= 2;
          v19 = v21-- == 1;
          v11 = v11 + (double)v23 * v16;
        }
        while ( !v19 );
        *v15 -= sub_10014A60(v12);
        v20 = v15 + 1;
        *v20 -= sub_10014A60(v11);
        v8 = v20 + 1;
        v9 = v13 - 20;
      }
      v7 = v24;
      v5 = a1;
      v2 = a2;
    }
    *(int *)(v5 + 12) += 4 * v7;
    v2[1] += 2 * v7;
    return 2 * v7;
  }
  return result;
}
#undef v21
#undef i
#undef v23
#undef v24


// ---- 10014070 sub_10014070
int __cdecl sub_10014070(int *a1)
{
  int result; // eax

  result = *a1 - a1[3];
  a1[3] = *a1;
  return result;
}

// ---- 10014090 sub_10014090
signed int __cdecl sub_10014090(_DWORD *a1)
{
  char frame_[8] __attribute__((aligned(8)));
#define v8 (*(signed int *)(frame_ + 0))
#define v9 (*(int *)(frame_ + 4))
  int v2; // ecx
  int v3; // edi
  int v4; // ebp
  int v5; // ebx
  signed int result; // eax
  int v7; // eax


  int v10; // [esp+1Ch] [ebp+4h]

  v2 = a1[24];
  v3 = a1[37];
  v4 = a1[20];
  v10 = a1[22];
  v5 = (int)a1 + 2 * v2 + 2244;
  result = a1[556] - v2 - 16;
  if ( result >= 0 )
  {
    result = (unsigned int)(a1[556] - v2) >> 4;
    v8 = result;
    v2 += 16 * result;
    v9 = v2;
    do
    {
      if ( (int)((a1[38] - v3) & 0xFFFFFFFE) >= 16 )
      {
        v4 = RDACCompress(v3, v5, v4);
        v7 = RDACExpand(v3, v5, v10);
        v2 = v9;
        v10 = v7;
        result = v8;
        v3 += 16;
        v5 += 32;
      }
      v8 = --result;
    }
    while ( result != 0 );
  }
  a1[37] = v3;
  a1[20] = v4;
  a1[22] = v10;
  a1[24] = v2;
  return result;
}
#undef v8
#undef v9


// ---- 10014140 sub_10014140
int __cdecl sub_10014140(_DWORD *a1)
{
  char frame_[88] __attribute__((aligned(8)));
#define v18 (*(int *)(frame_ + 4))
#define v19 (*(int *)(frame_ + 8))
#define v20 (*(int *)(frame_ + 12))
#define v21 (*(unsigned int *)(frame_ + 16))
#define v22 (*(int *)(frame_ + 20))
#define v23 ((_WORD *)(frame_ + 24))
#define v24 ((_BYTE *)(frame_ + 56))
  int v2; // ecx
  int v3; // edx
  int v4; // edi
  __int16 *v5; // ebx
  __int16 *v6; // ebp
  unsigned int v7; // eax
  int i; // eax
  __int16 v9; // cx
  __int16 *v10; // ebp
  __int16 v11; // dx
  int v12; // eax
  int v13; // edi
  int v14; // eax
  __int16 v15; // dx
  _WORD *v16; // ebx







  int v25; // [esp+68h] [ebp+4h]

  v2 = a1[24];
  v3 = a1[21];
  v25 = a1[20];
  v4 = a1[37];
  v19 = a1[22];
  v18 = v3;
  v5 = (__int16 *)a1 + v2 + 1122;
  v6 = v5;
  v20 = a1[23];
  if ( (int)(a1[556] - v2 - 32) >= 0 )
  {
    v7 = (unsigned int)(a1[556] - v2) >> 5;
    v21 = v7;
    v2 += 32 * v7;
    v22 = v2;
    do
    {
      if ( (int)((a1[38] - v4) & 0xFFFFFFFE) >= 32 )
      {
        for ( i = 0; i < 16; v23[i + 15] = v11 )
        {
          v9 = *v6;
          v10 = v6 + 1;
          v23[i++] = v9;
          v11 = *v10;
          v6 = v10 + 1;
        }
        v25 = RDACCompress(v4, v23, v25);
        v12 = RDACExpand(v4, v23, v19);
        v13 = v4 + 16;
        v19 = v12;
        v18 = RDACCompress(v13, v24, v18);
        v20 = RDACExpand(v13, v24, v20);
        v4 = v13 + 16;
        v14 = 0;
        do
        {
          v15 = v23[v14++];
          *v5 = v15;
          v16 = v5 + 1;
          *v16 = v23[v14 + 15];
          v5 = v16 + 1;
        }
        while ( v14 < 16 );
        v7 = v21;
        v2 = v22;
      }
      v21 = --v7;
    }
    while ( v7 != 0 );
  }
  a1[37] = v4;
  a1[20] = v25;
  a1[21] = v18;
  a1[22] = v19;
  a1[23] = v20;
  a1[24] = v2;
  return v20;
}
#undef v18
#undef v19
#undef v20
#undef v21
#undef v22
#undef v23
#undef v24


// ---- 10014290 sub_10014290
void __cdecl sub_10014290(int a1, int a2, int a3)
{
  int v3; // ecx
  __int16 *v4; // edx
  _WORD *v5; // ecx
  int v6; // eax
  int v7; // esi
  int v8; // eax
  int v9; // eax
  __int16 v10; // si

  if ( a3 > 0 )
  {
    v3 = *(int *)(a1 + 16);
    v4 = (__int16 *)(a1 + 2 * v3 + 20);
    *(int *)(a1 + 16) = a3 + v3;
    v5 = ((_WORD *)(uintptr_t)*(unsigned *)(a2));
    v6 = (*(int *)(a2 + 4) - *(int *)a2) >> 1;
    if ( a3 < v6 )
      v6 = a3;
    v7 = v6;
    v8 = v6 - 1;
    if ( v7 > 0 )
    {
      v9 = v8 + 1;
      do
      {
        v10 = *v4++;
        *v5++ = v10;
        --v9;
      }
      while ( v9 != 0 );
    }
    *(int *)a2 = v5;
  }
}

// ---- 100142e0 sub_100142E0
int __cdecl sub_100142E0(int a1, int a2, int *a3)
{
  int result; // eax
  unsigned int v4; // ebp

  result = *(_DWORD *)(a1 + 12) - *(_DWORD *)(a1 + 16) - 16;
  if ( result >= 0 )
  {
    v4 = (unsigned int)(*(_DWORD *)(a1 + 12) - *(_DWORD *)(a1 + 16)) >> 4;
    do
    {
      result = *a3;
      if ( (int)((a3[1] - *a3) & 0xFFFFFFFE) >= 24 )
      {
        sub_100144A0(a1 + 2 * *(_DWORD *)(a1 + 16) + 20, a2, result, 1);
        result = *a3 + 24;
        *a3 = result;
      }
      --v4;
      *(_DWORD *)(a1 + 16) += 16;
    }
    while ( v4 != 0 );
  }
  return result;
}

// ---- 10014340 sub_10014340
int __cdecl sub_10014340(int a1, int a2, int *a3)
{
  int result; // eax
  unsigned int v4; // ebp

  result = *(_DWORD *)(a1 + 12) - *(_DWORD *)(a1 + 16) - 32;
  if ( result >= 0 )
  {
    v4 = (unsigned int)(*(_DWORD *)(a1 + 12) - *(_DWORD *)(a1 + 16)) >> 5;
    do
    {
      result = *a3;
      if ( (int)((a3[1] - *a3) & 0xFFFFFFFE) >= 48 )
      {
        sub_100144A0(a1 + 2 * *(_DWORD *)(a1 + 16) + 20, a2, result, 2);
        sub_100144A0(a1 + 2 * *(_DWORD *)(a1 + 16) + 22, a2 + 1056, *a3 + 2, 2);
        result = *a3 + 48;
        *a3 = result;
      }
      --v4;
      *(_DWORD *)(a1 + 16) += 32;
    }
    while ( v4 != 0 );
  }
  return result;
}

// ---- 100143c0 sub_100143C0
int __cdecl sub_100143C0(int a1, int a2, int *a3)
{
  int result; // eax
  unsigned int v4; // ebp

  result = *(_DWORD *)(a1 + 12) - *(_DWORD *)(a1 + 16) - 8;
  if ( result >= 0 )
  {
    v4 = (unsigned int)(*(_DWORD *)(a1 + 12) - *(_DWORD *)(a1 + 16)) >> 3;
    do
    {
      result = *a3;
      if ( (int)((a3[1] - *a3) & 0xFFFFFFFE) >= 24 )
      {
        sub_100145C0(a1 + 2 * *(_DWORD *)(a1 + 16) + 20, a2, result, 1);
        result = *a3 + 24;
        *a3 = result;
      }
      --v4;
      *(_DWORD *)(a1 + 16) += 8;
    }
    while ( v4 != 0 );
  }
  return result;
}

// ---- 10014420 sub_10014420
int __cdecl sub_10014420(int a1, int a2, int *a3)
{
  int result; // eax
  unsigned int v4; // ebp

  result = *(_DWORD *)(a1 + 12) - *(_DWORD *)(a1 + 16) - 16;
  if ( result >= 0 )
  {
    v4 = (unsigned int)(*(_DWORD *)(a1 + 12) - *(_DWORD *)(a1 + 16)) >> 4;
    do
    {
      result = *a3;
      if ( (int)((a3[1] - *a3) & 0xFFFFFFFE) >= 48 )
      {
        sub_100145C0(a1 + 2 * *(_DWORD *)(a1 + 16) + 20, a2, result, 2);
        sub_100145C0(a1 + 2 * *(_DWORD *)(a1 + 16) + 22, a2 + 1056, *a3 + 2, 2);
        result = *a3 + 48;
        *a3 = result;
      }
      --v4;
      *(_DWORD *)(a1 + 16) += 16;
    }
    while ( v4 != 0 );
  }
  return result;
}

// ---- 100144a0 sub_100144A0
int __cdecl sub_100144A0(__int16 *a1, int *a2, int a3, int a4)
{
  char frame_[112] __attribute__((aligned(8)));
#define i (*(int *)(frame_ + 4))
#define v31 (*(int *)(frame_ + 8))
#define v32 (*(double *)(frame_ + 8))
#define v33 (*(double *)(frame_ + 8))
#define v34 ((_BYTE *)(frame_ + 16))
  int v4; // edx
  int v5; // edi
  int *v7; // ecx
  double *v8; // eax
  __int16 *v9; // esi
  int v10; // edx
  double v11; // st7
  double *v12; // eax
  double v13; // st7
  int v14; // edx
  double v15; // st6
  int v16; // edx
  double v17; // st7
  double v18; // st6
  double v19; // st7
  int v20; // edx
  double v21; // st6
  int v22; // edx
  double v23; // st5
  int v24; // edx
  double v25; // st6
  double v26; // st5
  int v27; // edx
  int v28; // edx






  v4 = *a2;
  v5 = a4;
  v7 = a2 + 8;
  v8 = (double *)&unk_1001E100;
  for ( i = 8; i != 0; --i )
  {
    v31 = *a1;
    v9 = &a1[v5];
    v10 = v4 + 1;
    *(double *)&v7[2 * v10 - 2] = (double)v31;
    v10 -= 2;
    v11 = (double)*v9;
    a1 = &v9[v5];
    v12 = v8 + 4;
    *(double *)&v7[2 * v10 + 4] = v11;
    v13 = v11 * *(v12 - 4);
    v14 = v10 & 0x7F;
    v8 = v12 - 4;
    v15 = *(double *)&v7[2 * v14] * v8[1];
    v16 = ((_BYTE)v14 - 2) & 0x7F;
    v17 = v13 + v15;
    v18 = *(double *)&v7[2 * v16] * v8[2];
    v16 -= 2;
    v32 = v18 + v17;
    v19 = *(double *)&v7[2 * v16 + 2];
    v20 = v16 & 0x7F;
    v21 = *(double *)&v7[2 * v20] * v8[3];
    v22 = ((_BYTE)v20 - 2) & 0x7F;
    v23 = *(double *)&v7[2 * v22] * v8[4];
    v24 = ((_BYTE)v22 - 2) & 0x7F;
    v25 = v21 + v32 + v23;
    v26 = *(double *)&v7[2 * v24] * v8[5];
    v27 = v24 - 1;
    v33 = v26 + v25;
    if ( (v27 & 2) == 0 )
    {
      v19 = -v19;
      v33 = -v33;
    }
    *(double *)&v7[2 * v27] = v19;
    v28 = v27 + 1;
    *(double *)&v7[2 * v28] = v33;
    v4 = ((_BYTE)v28 + 11) & 0x7F;
  }
  *a2 = v4;
  sub_10014640(v34, v7, a2, a2 + 1);
  return sub_100149C0(v34, a3, a4);
}
#undef i
#undef v31
#undef v32
#undef v33
#undef v34


// ---- 100145c0 sub_100145C0
int __cdecl sub_100145C0(__int16 *a1, int *a2, int a3, int a4)
{
  char frame_[96] __attribute__((aligned(8)));
#define v10 ((_BYTE *)(frame_ + 0))
  int v4; // edi
  int v6; // ecx
  char v7; // al
  double v8; // st7


  v4 = 8;
  v6 = (int)&a2[2 * *a2 + 8];
  v7 = *a2 + 8;
  do
  {
    v6 += 8;
    v8 = (double)*a1;
    a1 += a4;
    --v4;
    *(double *)(v6 - 8) = v8;
  }
  while ( v4 != 0 );
  *a2 = v7 & 0x7F;
  sub_10014860(v10, a2 + 8, a2, a2 + 1);
  return sub_100149C0(v10, a3, a4);
}
#undef v10


// ---- 10014640 sub_10014640
int __cdecl sub_10014640(double *a1, int a2, int *a3, int *a4)
{
  char frame_[976] __attribute__((aligned(8)));
#define v33 (*(int *)(frame_ + 0))
#define v34 (*(double *)(frame_ + 0))
#define v35 (*(double *)(frame_ + 0))
#define v36 (*(int *)(frame_ + 8))
#define v37 (*(double *)(frame_ + 8))
#define v38 (*(double *)(frame_ + 16))
#define v39 (*(double *)(frame_ + 16))
#define v40 (*(int *)(frame_ + 28))
#define v41 (*(int *)(frame_ + 32))
#define v43 (*(double *)(frame_ + 40))
#define v44 (*(double *)(frame_ + 48))
#define v45 ((_BYTE *)(frame_ + 64))
  double *v4; // ecx
  int v5; // eax
  double *v6; // edx
  int i; // edi
  double v8; // st7
  int v9; // eax
  double v10; // st7
  int *v11; // edi
  char *v13; // edx
  double v14; // st7
  int v15; // ebx
  int v16; // ecx
  double v17; // st6
  double v18; // st5
  double v19; // st4
  double *v20; // eax
  double *v21; // edi
  double *v22; // edx
  double v23; // st3
  double v24; // st3
  double v25; // st3
  int v26; // eax
  double v27; // st7
  double v28; // st7
  int v29; // eax
  double *v30; // esi
  bool v31; // zf
  int result; // eax









  int *v42; // [esp+34h] [ebp-3ACh]




  v4 = (double *)v45;
  v5 = ((_BYTE)*a3 + 4) & 0x7F;
  v6 = &dbl_1001E130;
  for ( i = 57; i != 0; --i )
  {
    v8 = *(double *)(a2 + 8 * v5) * *v6;
    v4 += 2;
    ++v6;
    v9 = v5 + 2;
    *(v4 - 2) = v8;
    v10 = *(double *)(a2 + 8 * v9 - 8) * *(v6 - 1);
    v5 = v9 & 0x7F;
    *(v4 - 1) = v10;
  }
  v11 = a4;
  v42 = a4;
  v13 = (char *)(&unk_1001E538 - (_UNKNOWN *)a4);
  v40 = 3;
  while ( 1 )
  {
    v14 = 0.0;
    v15 = *(int *)((char *)v11 + (int)v13);
    v16 = *v11;
    v17 = 0.0;
    v18 = 0.0;
    v19 = 0.0;
    v20 = (double *)v45;
    v41 = 8 * v15;
    v33 = v15;
    v21 = (double *)((char *)&unk_1001E418 + 8 * *v11);
    v22 = (double *)((char *)&unk_1001E2F8 + 8 * v16);
    v36 = 57;
    while ( 1 )
    {
      v23 = *v21 * *v20;
      v16 += v15;
      v20 += 2;
      v17 = v17 + v23;
      v19 = v19 + *(v20 - 2) * *v22;
      v24 = *(v20 - 1) * *v22;
      v22 = (double *)((char *)v22 + v41);
      v14 = v14 + v24;
      v25 = *v21 * *(v20 - 1);
      v21 = (double *)((char *)v21 + v41);
      v18 = v18 + v25;
      if ( v16 >= 36 )
      {
        v16 -= 36;
        v22 -= 36;
        v21 -= 36;
      }
      if ( --v36 == 0 )
        break;
      v15 = v33;
    }
    v26 = v41 + *v42;
    *v42 = v26;
    v38 = v17 * 0.000030517578125;
    v27 = v14 * 0.000030517578125;
    v34 = v18 * 0.000030517578125;
    v37 = v19 * 0.000030517578125;
    v43 = v27 + v38;
    v44 = v38 - v27;
    v39 = v34 + v37;
    v28 = v34 - v37;
    v35 = v34 - v37;
    if ( v26 >= 36 )
    {
      do
      {
        v29 = *v42 - 36;
        *v42 = v29;
      }
      while ( v29 >= 36 );
    }
    *a1 = sub_10014A00(v43, v35);
    v30 = a1 + 1;
    *v30++ = sub_10014A40(v43, v35);
    *v30++ = sub_10014A00(v44, v39);
    *v30 = sub_10014A40(v44, v39);
    a1 = v30 + 1;
    v11 = v42 + 1;
    result = v40 - 1;
    v31 = v40 == 1;
    ++v42;
    --v40;
    if ( v31 )
      break;
    v13 = (char *)(&unk_1001E538 - (_UNKNOWN *)a4);
  }
  return result;
}
#undef v33
#undef v34
#undef v35
#undef v36
#undef v37
#undef v38
#undef v39
#undef v40
#undef v41
#undef v43
#undef v44
#undef v45


// ---- 10014860 sub_10014860
int __cdecl sub_10014860(double *a1, int a2, int *a3, int *a4)
{
  char frame_[488] __attribute__((aligned(8)));
#define v23 (*(int *)(frame_ + 0))
#define v24 (*(double *)(frame_ + 0))
#define j (*(int *)(frame_ + 8))
#define v26 (*(int *)(frame_ + 20))
#define v27 (*(int *)(frame_ + 24))
#define v29 (*(char *)(frame_ + 32))
  int v4; // edx
  int v5; // eax
  int v6; // ecx
  double v7; // st7
  int *v8; // edi
  char *v9; // edx
  int v10; // eax
  double v11; // st7
  double v12; // st6
  double *v13; // ecx
  double *v14; // esi
  double *v15; // edx
  double v16; // st5
  double v17; // st5
  int v18; // eax
  double v19; // st7
  int v20; // eax
  bool v21; // zf
  int result; // eax





  char *i; // [esp+2Ch] [ebp-1CCh]


  v4 = 57;
  v5 = ((_BYTE)*a3 - 60) & 0x7F;
  v6 = 0;
  do
  {
    v7 = *(double *)(a2 + 8 * v5) * (&dbl_1001E130)[v6++];
    v5 = ((_BYTE)v5 + 1) & 0x7F;
    --v4;
    *(double *)((char *)&v27 + v6 * 8) = v7;
  }
  while ( v4 != 0 );
  v8 = a4;
  v9 = (char *)(&unk_1001E544 - (_UNKNOWN *)a4);
  v26 = 6;
  for ( i = (char *)(&unk_1001E544 - (_UNKNOWN *)a4); ; v9 = i )
  {
    v10 = *v8;
    v11 = 0.0;
    v12 = 0.0;
    v23 = *(int *)((char *)v8 + (int)v9);
    v13 = (double *)&v29;
    v27 = 8 * v23;
    v14 = (double *)((char *)&unk_1001E2F8 + 8 * v10);
    v15 = (double *)((char *)&unk_1001E418 + 8 * v10);
    for ( j = 57; j != 0; --j )
    {
      v16 = *v13++ * *v15;
      v10 += v23;
      v12 = v12 + v16;
      v17 = *(v13 - 1) * *v14;
      v15 = (double *)((char *)v15 + v27);
      v14 = (double *)((char *)v14 + v27);
      v11 = v11 - v17;
      if ( v10 >= 36 )
      {
        v10 -= 36;
        v15 -= 36;
        v14 -= 36;
      }
    }
    v18 = v27 + *v8;
    *v8 = v18;
    v24 = v12 * 0.00006103515625;
    v19 = v11 * 0.00006103515625;
    if ( v18 >= 36 )
    {
      do
      {
        v20 = *v8 - 36;
        *v8 = v20;
      }
      while ( v20 >= 36 );
    }
    *a1 = sub_10014A00(v24, v19);
    a1[1] = sub_10014A40(v24, v19);
    ++v8;
    result = v26 - 1;
    v21 = v26 == 1;
    a1 += 2;
    --v26;
    if ( v21 )
      break;
  }
  return result;
}
#undef v23
#undef v24
#undef j
#undef v26
#undef v27
#undef v29


// ---- 100149c0 sub_100149C0
__int64 __cdecl sub_100149C0(int a1, _WORD *a2, int a3)
{
  int *v4; // esi
  __int64 result; // rax

  v4 = (int *)&unk_1001E55C;
  do
  {
    result = (__int64)(*(double *)(a1 + 8 * *v4) * 32767.0);
    *a2 = result;
    ++v4;
    a2 += a3;
  }
  while ( (int)v4 < (int)&dword_1001E58C );
  return result;
}

// ---- 10014a00 sub_10014A00
double __cdecl sub_10014A00(double a1, double a2)
{
  char v3; // c3

  if ( a1 != 0.0 )
    return atan2(a2, a1) * 0.318309886183791;
  if ( a2 < 0.0 )
    return -0.5;
  return 0.5;
}

// ---- 10014a40 sub_10014A40
double __cdecl sub_10014A40(double a1, double a2)
{
  return sqrt(a1 * a1 + a2 * a2);
}

// ---- 10014a60 sub_10014A60
__int16 __cdecl sub_10014A60(double a1)
{
  __int64 v1; // rax

  if ( a1 <= 32767.0 )
  {
    if ( a1 >= -32767.0 )
      return (__int64)a1;
    else
      LOWORD(v1) = -32767;
  }
  else
  {
    LOWORD(v1) = 0x7FFF;
  }
  return v1;
}

// ---- 10015460 RDACCompress
int __cdecl RDACCompress(_BYTE *a1, int a2, int a3)
{
  char frame_[40] __attribute__((aligned(8)));
#define v29 (*(int *)(frame_ + 4))
#define v30 (*(int *)(frame_ + 8))
#define v31 (*(unsigned int *)(frame_ + 12))
#define v32 (*(int *)(frame_ + 16))
#define v33 (*(int *)(frame_ + 20))
#define v34 (*(int *)(frame_ + 24))
#define v35 (*(int *)(frame_ + 28))
#define v36 (*(int *)(frame_ + 32))
#define v37 (*(int *)(frame_ + 36))
  int v3; // eax
  int v4; // ebp
  int v5; // edi
  unsigned int v6; // esi
  unsigned int v7; // ebx
  unsigned int v8; // ecx
  int v9; // edx
  int v10; // ebp
  unsigned int i; // eax
  int result; // eax
  char v13; // cl
  int v14; // eax
  char v15; // dl
  _BYTE *v16; // esi
  int v17; // eax
  _BYTE *v18; // edi
  char v19; // cl
  int v20; // eax
  _BYTE *v21; // edi
  char v22; // dl
  char v23; // cl
  int v24; // eax
  char v25; // dl
  char v26; // dl
  int v27; // eax
  char v28; // dl










  v37 = 0;
  v36 = 0;
  v35 = 0;
  v34 = 0;
  v33 = 0;
  v32 = 0;
  v3 = sub_10016100(a2, a3, &v32);
  v30 = a2 + 16;
  sub_10016100(a2 + 16, v3, &v32);
  v4 = 2 * v37;
  v5 = v37 | ((v34 | v33 | v32 | 0x7FE) >> 1);
  v31 = v37 | ((v36 | ((v33 | v32 | 0x3FC) >> 1)) >> 1);
  v6 = (2 * v37) | ((v36 | ((v35 | ((v32 | 0x3F0) >> 1)) >> 2)) >> 1);
  if ( v6 > 0x7FF )
    v6 = v4 | ((v36 | 0x1FFE) >> 1);
  v7 = v4 | ((v36 | ((v35 | ((v32 | 0xFC0) >> 4)) >> 1)) >> 1);
  v9 = v37 | ((v34 | v33 | v32 | 0x7FE) >> 1);
  v29 = v9;
  if ( v31 < (v31 ^ (v5 | v31)) )
  {
    v29 = v37 | ((v36 | ((v33 | v32 | 0x3FC) >> 1)) >> 1);
    v9 = v29;
  }
  if ( v6 < (v6 ^ (v6 | v9)) )
  {
    v29 = v6;
    v9 = v6;
  }
  if ( v7 < (v7 ^ (v7 | v9)) )
  {
    v29 = v4 | ((v36 | ((v35 | ((v32 | 0xFC0) >> 4)) >> 1)) >> 1);
    v9 = v29;
  }
  v8 = v36 | v4 | ((v35 | ((v32 | 0x1F80) >> 5)) >> 2);
  if ( v8 < (v8 ^ (v8 | v9)) )
  {
    v29 = v36 | v4 | ((v35 | ((v32 | 0x1F80) >> 5)) >> 2);
    v9 = v29;
  }
  v10 = 9;
  for ( i = v9; i < 0x4000; --v10 )
    i *= 2;
  dword_100358BC = v10;
  sub_100162E0(v10);
  if ( v10 == 9 )
  {
    sub_10015760(a1, a2);
    result = sub_10015760(a1 + 2, v30);
    v13 = a1[2] | 0xF0;
    *a1 |= 0xE0u;
    a1[2] = v13;
    return result;
  }
  if ( v29 == v5 )
  {
    v14 = sub_10015860(a1, a2, a3);
    result = sub_10015860(a1 + 2, v30, v14);
    v15 = (16 * (v10 - 26)) | a1[2];
    *a1 |= (v10 - 26) & 0xF0;
    a1[2] = v15;
    return result;
  }
  if ( v29 == v31 )
  {
    v16 = a1;
    v17 = sub_100159E0(a1, a2, a3);
    v18 = a1 + 2;
    result = sub_100159E0(a1 + 2, v30, v17);
    v19 = v10 + 4;
LABEL_27:
    v26 = (v19 << 6) | *v18;
    *v16 |= 16 * (v19 & 0xFC);
    *v18 = v26;
    return result;
  }
  if ( v29 == v6 )
  {
    v16 = a1;
    v20 = sub_10015B80(a1, a2, a3);
    v21 = a1 + 2;
    result = sub_10015B80(a1 + 2, v30, v20);
    if ( v10 == 6 )
    {
      v22 = *a1 | 0xF0;
      *v21 |= 0xA0u;
      *a1 = v22;
      return result;
    }
    v23 = v10 + 55;
  }
  else
  {
    v16 = a1;
    if ( v29 == v7 )
    {
      v24 = sub_10015D70(a1, a2, a3);
      v18 = a1 + 2;
      result = sub_10015D70(a1 + 2, v30, v24);
      if ( v10 == 4 )
      {
        v25 = *a1 | 0xC0;
        *v18 |= 0xC0u;
        *a1 = v25;
        return result;
      }
      v19 = v10 + 2;
      goto LABEL_27;
    }
    v27 = sub_10015F40(a1, a2, a3);
    v21 = a1 + 2;
    result = sub_10015F40(a1 + 2, v30, v27);
    v23 = v10 + 51;
  }
  v28 = (32 * v23) | *v21;
  *v16 |= 4 * (v23 & 0xF8);
  *v21 = v28;
  return result;
}
#undef v29
#undef v30
#undef v31
#undef v32
#undef v33
#undef v34
#undef v35
#undef v36
#undef v37


// ---- 100159e0 sub_100159E0
int __cdecl sub_100159E0(_BYTE *a1, __int16 *a2, int a3)
{
  char frame_[16] __attribute__((aligned(8)));
#define v15 (*(int *)(frame_ + 0))
#define v16 (*(int *)(frame_ + 4))
#define v17 (*(int *)(frame_ + 4))
#define v18 (*(int *)(frame_ + 8))
#define v19 (*(int *)(frame_ + 8))
#define v20 (*(int *)(frame_ + 12))
#define v21 (*(int *)(frame_ + 12))
  int v3; // ebx
  int v5; // edi
  int v6; // edi
  unsigned int v7; // esi
  int v8; // ebp
  char v9; // cl
  int v10; // eax
  char v11; // cl
  unsigned int v12; // eax
  unsigned int v13; // esi







  int v22; // [esp+28h] [ebp+8h]
  unsigned int v23; // [esp+2Ch] [ebp+Ch]

  v3 = dword_100358C0;
  v5 = dword_100358C0 & a2[3];
  v22 = dword_100358C4 | dword_100358C0 & a2[7];
  v6 = dword_100358C4 | v5;
  v16 = sub_10016220(a2[1], v6 + a3, 7);
  v18 = v16 + ((v6 + a3) >> 1);
  v15 = sub_10016220(a2[5], v6 + v22, 7);
  v20 = v15 + ((v6 + v22) >> 1);
  v7 = sub_10016220(*a2, a3 + v18, 6);
  v19 = sub_10016220(a2[2], v6 + v18, 6);
  v23 = sub_10016220(a2[4], v6 + v20, 6);
  v8 = sub_10016220(a2[6], v22 + v20, 6);
  v9 = 23 - dword_100358BC + 1;
  v21 = (v3 & v6) << (23 - dword_100358BC);
  v17 = (v3 & v16) << v9;
  v10 = (v3 & v15) << v9;
  v11 = 23 - dword_100358BC + 2;
  v12 = (((v3 & v22) << (23 - dword_100358BC)) | ((((v10 | ((v3 & v23) << v11 >> 8)) >> 7) | ((v3 & v8) << v11)) >> 9)) >> 2;
  *a1 = HIBYTE(v12);
  a1[1] = BYTE2(v12);
  a1[5] = v12;
  a1[4] = BYTE1(v12);
  v13 = ((v3 & v23) << v11 << 6) | ((v21 | ((((v3 & v19) << v11) | ((v17 | ((v3 & v7) << v11 >> 8)) >> 7)) >> 9)) >> 1);
  a1[8] = HIBYTE(v13);
  a1[9] = BYTE2(v13);
  a1[12] = BYTE1(v13);
  a1[13] = v13;
  return v22;
}
#undef v15
#undef v16
#undef v17
#undef v18
#undef v19
#undef v20
#undef v21


// ---- 10015b80 sub_10015B80
int __cdecl sub_10015B80(_BYTE *a1, __int16 *a2, int a3)
{
  char frame_[16] __attribute__((aligned(8)));
#define v17 (*(int *)(frame_ + 0))
#define v18 (*(int *)(frame_ + 4))
#define v19 (*(int *)(frame_ + 8))
#define v20 (*(int *)(frame_ + 8))
#define v21 (*(int *)(frame_ + 12))
  int v4; // edi
  int v5; // eax
  int v6; // esi
  int v7; // esi
  int v8; // ebp
  unsigned int v9; // esi
  int v10; // eax
  char v11; // cl
  int v12; // ebx
  char v13; // cl
  unsigned int v14; // eax
  unsigned int v15; // esi





  int v22; // [esp+2Ch] [ebp+8h]
  int v23; // [esp+2Ch] [ebp+8h]
  unsigned int v24; // [esp+30h] [ebp+Ch]

  v4 = dword_100358C0;
  v17 = dword_100358C4 | dword_100358C0 & a2[7];
  if ( dword_100358BC == 6 )
  {
    v6 = dword_100358C4 | dword_100358C0 & a2[3];
  }
  else
  {
    v5 = dword_100358C4 | dword_100358C0 & a2[7];
    v6 = sub_10016220(a2[3], v5 + a3, 9) + ((v5 + a3) >> 1);
  }
  v22 = v6;
  v7 = a3 + v6;
  v8 = sub_10016220(a2[1], v7, 7);
  v19 = v8 + (v7 >> 1);
  v18 = sub_10016220(a2[5], v22 + v17, 7);
  v21 = v18 + ((v22 + v17) >> 1);
  v9 = sub_10016220(*a2, a3 + v19, 5);
  v20 = sub_10016220(a2[2], v22 + v19, 5);
  v24 = sub_10016220(a2[4], v22 + v21, 5);
  v10 = sub_10016220(a2[6], v17 + v21, 5);
  v11 = 6 - dword_100358BC + 18;
  v12 = (v4 & v18) << v11;
  v23 = (v4 & v8) << v11;
  v13 = 6 - dword_100358BC + 20;
  v14 = (((_WORD)(v4 & v17) << 15 << (6 - dword_100358BC))
       | ((((v12 | ((v4 & v24) << v13 >> 8)) >> 6) | ((v4 & v10) << v13)) >> 11)) >> 3;
  a1[5] = v14;
  *a1 = HIBYTE(v14);
  a1[1] = BYTE2(v14);
  a1[4] = BYTE1(v14);
  v15 = (16 * ((v4 & v24) << v13))
      | ((v23 | ((((v4 & v20) << v13) | ((v23 | ((v4 & v9) << v13 >> 8)) >> 6)) >> 10)) >> 2);
  a1[13] = v15;
  a1[8] = HIBYTE(v15);
  a1[9] = BYTE2(v15);
  a1[12] = BYTE1(v15);
  return v17;
}
#undef v17
#undef v18
#undef v19
#undef v20
#undef v21


// ---- 10015d70 sub_10015D70
int __cdecl sub_10015D70(_BYTE *a1, __int16 *a2, int a3)
{
  char frame_[24] __attribute__((aligned(8)));
#define v14 (*(int *)(frame_ + 4))
#define v15 (*(int *)(frame_ + 8))
#define v16 (*(int *)(frame_ + 8))
#define v17 (*(int *)(frame_ + 12))
#define v18 (*(int *)(frame_ + 12))
#define v19 (*(int *)(frame_ + 16))
#define v20 (*(int *)(frame_ + 16))
#define v21 (*(int *)(frame_ + 20))
  int v4; // edi
  int v5; // ebp
  unsigned int v6; // esi
  int v7; // eax
  char v8; // cl
  int v9; // edx
  char v10; // cl
  unsigned int v11; // edx
  unsigned int v12; // ecx








  int v22; // [esp+2Ch] [ebp+8h]
  int v23; // [esp+30h] [ebp+Ch]
  unsigned int v24; // [esp+30h] [ebp+Ch]

  v4 = dword_100358C0;
  v5 = dword_100358C4 | dword_100358C0 & a2[7];
  v17 = sub_10016220(a2[3], a3 + v5, 8);
  v22 = v17 + ((a3 + v5) >> 1);
  v15 = sub_10016220(a2[1], a3 + v22, 7);
  v19 = v15 + ((a3 + v22) >> 1);
  v14 = sub_10016220(a2[5], v22 + v5, 7);
  v21 = v14 + ((v22 + v5) >> 1);
  v6 = sub_10016220(*a2, a3 + v19, 5);
  v20 = sub_10016220(a2[2], v22 + v19, 5);
  v23 = sub_10016220(a2[4], v22 + v21, 5);
  v7 = sub_10016220(a2[6], v5 + v21, 5);
  v8 = 4 - dword_100358BC + 20;
  v18 = (v4 & v17) << (4 - dword_100358BC + 19);
  v16 = (v4 & v15) << v8;
  v9 = (v4 & v14) << v8;
  v10 = 4 - dword_100358BC + 22;
  v24 = (v4 & v23) << v10;
  v11 = (((_WORD)(v4 & v5) << 15 << (4 - dword_100358BC))
       | ((((v4 & v7) << v10) | ((v9 | (v24 >> 8)) >> 6)) >> 13)) >> 2;
  a1[5] = v11;
  *a1 = HIBYTE(v11);
  a1[1] = BYTE2(v11);
  a1[4] = BYTE1(v11);
  v12 = (8 * v24) | ((v18 | ((((v4 & v20) << v10) | ((v16 | ((v4 & v6) << v10 >> 8)) >> 6)) >> 9)) >> 3);
  a1[13] = v12;
  a1[8] = HIBYTE(v12);
  a1[9] = BYTE2(v12);
  a1[12] = BYTE1(v12);
  return v5;
}
#undef v14
#undef v15
#undef v16
#undef v17
#undef v18
#undef v19
#undef v20
#undef v21


// ---- 10016100 sub_10016100
int __cdecl sub_10016100(__int16 *a1, int a2, int *a3)
{
  int v4; // ebp
  int v5; // ebx
  int v6; // ebp
  int v7; // eax
  int v8; // ebp
  int v9; // eax
  int v11; // [esp+14h] [ebp+4h]

  v4 = a1[7];
  v11 = v4;
  *a3 |= sub_100162D0(v4);
  v5 = a1[3];
  a3[1] |= sub_100162D0(v5);
  a3[3] |= sub_100162D0(v5 - ((a2 + v4) >> 1));
  v6 = a1[1];
  a3[2] |= sub_100162D0(v6);
  a3[4] |= sub_100162D0(v6 - ((v5 + a2) >> 1));
  v7 = sub_100162D0(a1[2] - ((v5 + v6) >> 1));
  a3[5] |= sub_100162D0(*a1 - ((a2 + v6) >> 1)) | v7;
  v8 = a1[5];
  a3[2] |= sub_100162D0(v8);
  a3[4] |= sub_100162D0(v8 - ((v5 + v11) >> 1));
  v9 = sub_100162D0(a1[4] - ((v5 + v8) >> 1));
  a3[5] |= sub_100162D0(a1[6] - ((v11 + v8) >> 1)) | v9;
  return v11;
}

// ---- 10016220 sub_10016220
int __cdecl sub_10016220(int a1, int a2, char a3)
{
  char v3; // cl
  int v4; // edi
  int v5; // esi
  int v6; // edx
  int result; // eax
  int v8; // esi

  v3 = dword_100358BC + a3;
  v4 = a2 >> 1;
  v5 = a1 - (a2 >> 1);
  if ( v5 >> (dword_100358BC + a3) != v5 >> (dword_100358BC + a3) >> 1 )
  {
    if ( v5 <= 0 )
      v6 = -1 << v3;
    else
      v6 = (1 << v3) - 1;
    return dword_100358C4 | v6 & dword_100358C0;
  }
  else
  {
    result = dword_100358C4 | v5 & dword_100358C0;
    v8 = result + v4;
    if ( (result + v4) >> 15 != (result + v4) >> 16 )
    {
      return (v8 ^ (_WORD)dword_100358C0) - v4;
    }
    else if ( v8 == -32768 )
    {
      result += 2 * dword_100358C4;
    }
  }
  return result;
}

// ---- 100162d0 sub_100162D0
int __cdecl sub_100162D0(int a1)
{
  int result; // eax

  result = a1;
  if ( a1 < 0 )
    return ~a1;
  return result;
}

// ---- 100162e0 sub_100162E0
int __cdecl sub_100162E0(char a1)
{
  dword_100358C0 = -1 << a1;
  dword_100358C4 = 1 << a1 >> 1;
  return -1 << a1;
}

// ---- 10016300 RDACExpand
int __cdecl RDACExpand(_BYTE *a1, int a2, int a3)
{
  _WORD v3; // cx
  int v4; // esi
  int v5; // esi
  int v6; // edi
  _WORD v7; // dx
  int v8; // ebx
  int v9; // ebx
  int v10; // ebp
  int v11; // eax
  int (__cdecl *v13)(int, int, int, int); // [esp+14h] [ebp+4h]

  LOBYTE(v3) = 0;
  HIBYTE(v3) = a1[4];
  v4 = v3 | (a1[1] << 16) | (*a1 << 24);
  LOBYTE(v3) = 0;
  HIBYTE(v3) = a1[6];
  v5 = a1[5] | v4;
  v6 = a1[7] | v3 | (a1[3] << 16) | (a1[2] << 24);
  LOBYTE(v7) = 0;
  HIBYTE(v7) = a1[12];
  v8 = v7 | (a1[9] << 16) | (a1[8] << 24);
  HIBYTE(v7) = a1[14];
  LOBYTE(v7) = a1[15];
  v9 = a1[13] | v8;
  v10 = v7 | (a1[11] << 16) | (a1[10] << 24);
  v13 = (int (__cdecl *)(int, int, int, int))*(&off_100201F8 + ((&byte_1001E5D8)[(v6 >> 28) & 0xF | (v5 >> 24) & 0xF0] & 7));
  dword_10035C40 = (&byte_1001E5D8)[(v6 >> 28) & 0xF | (v5 >> 24) & 0xF0] >> 3;
  sub_10016DF0(dword_10035C40);
  v11 = v13(v5, v9, a2, a3);
  return v13(v6, v10, a2 + 16, v11);
}

// ---- 10016630 sub_10016630
int __cdecl sub_10016630(int a1, unsigned int a2, _WORD *a3, int a4)
{
  char frame_[24] __attribute__((aligned(8)));
#define v12 (*(int *)(frame_ + 4))
#define v13 (*(int *)(frame_ + 8))
#define v14 (*(int *)(frame_ + 8))
#define v15 (*(int *)(frame_ + 12))
#define v16 (*(int *)(frame_ + 16))
  int v4; // edx
  int v5; // esi
  int v6; // edi
  int v7; // ebx
  char v8; // cl
  int v9; // eax
  int v10; // esi





  int v17; // [esp+28h] [ebp+4h]
  int v18; // [esp+2Ch] [ebp+8h]
  int v19; // [esp+2Ch] [ebp+8h]

  v4 = a1 << 11;
  v5 = a1 << 18;
  v6 = (a1 << 26) | (a2 >> 6);
  v18 = 2 * a2;
  v7 = v18 << 9;
  v13 = v18 << 16;
  v16 = v18 << 24;
  v8 = 23 - dword_10035C40;
  v12 = dword_100358C8;
  v9 = (4 * a1) >> (23 - dword_10035C40);
  v17 = dword_100358CC;
  v15 = dword_100358CC | dword_100358C8 & v9;
  a3[7] = v15;
  v19 = v17 | v12 & (v18 >> v8++);
  a3[3] = v19;
  v14 = ((v19 + a4) >> 1) + (v17 | v12 & (v13 >> v8));
  a3[1] = v14;
  v10 = ((v15 + v19) >> 1) + (v17 | v12 & (v5 >> v8++));
  a3[5] = v10;
  *a3 = ((v14 + a4) >> 1) + (v17 | (v16 >> v8));
  a3[2] = ((v19 + v14) >> 1) + (v17 | v12 & (v7 >> v8));
  a3[4] = ((v10 + v19) >> 1) + (v17 | v12 & (v6 >> v8));
  a3[6] = ((v15 + v10) >> 1) + (v17 | v12 & (v4 >> v8));
  return v15;
}
#undef v12
#undef v13
#undef v14
#undef v15
#undef v16


// ---- 100167b0 sub_100167B0
int __cdecl sub_100167B0(int a1, unsigned int a2, _WORD *a3, int a4)
{
  char frame_[16] __attribute__((aligned(8)));
#define v20 (*(int *)(frame_ + 0))
#define v21 (*(int *)(frame_ + 4))
#define v22 (*(int *)(frame_ + 8))
#define v23 (*(int *)(frame_ + 12))
  int v4; // eax
  int v5; // esi
  int v6; // edx
  int v7; // edi
  int v8; // ebp
  int v9; // ebx
  int result; // eax
  int v11; // edx
  char v12; // cl
  char v13; // cl
  int v14; // ebx
  int v15; // esi
  char v16; // cl
  int v17; // ebx
  int v18; // edi
  int v19; // edi




  int v24; // [esp+24h] [ebp+4h]
  int v25; // [esp+28h] [ebp+8h]

  v4 = 8 * a1;
  v23 = a1 << 14;
  v5 = a1 << 20;
  v6 = 4 * a2;
  v7 = a2 << 12;
  v8 = dword_100358CC;
  v9 = a2 << 18;
  v21 = (a1 << 28) | (a2 >> 4);
  v20 = a2 << 26;
  v24 = dword_100358CC;
  v25 = dword_100358C8;
  if ( dword_10035C40 == 6 )
  {
    result = dword_100358CC | dword_100358C8 & (__int16)(v4 >> 15);
    a3[7] = result;
    v11 = v8 | v25 & (v6 >> 16);
    a3[3] = v11;
    v12 = 18;
  }
  else
  {
    result = dword_100358CC | dword_100358C8 & (v4 >> (21 - dword_10035C40));
    v13 = 21 - dword_10035C40 + 1;
    a3[7] = result;
    v11 = ((result + a4) >> 1) + (v24 | v25 & (v6 >> v13));
    v12 = v13 + 2;
    a3[3] = v11;
    v8 = v24;
  }
  v14 = v9 >> v12;
  v15 = v5 >> v12;
  v16 = v12 + 2;
  v17 = ((v11 + a4) >> 1) + (v8 | v25 & v14);
  a3[1] = v17;
  v22 = ((v11 + result) >> 1) + (v24 | v25 & v15);
  a3[5] = v22;
  *a3 = ((v17 + a4) >> 1) + (v24 | (v20 >> v16));
  v18 = ((v11 + v17) >> 1) + (v24 | v25 & (v7 >> v16));
  if ( v18 > 0x7FFF )
    LOWORD(v18) = 0x7FFF;
  a3[2] = v18;
  v19 = ((v22 + v11) >> 1) + (v24 | v25 & (v21 >> v16));
  if ( v19 > 0x7FFF )
    LOWORD(v19) = 0x7FFF;
  a3[4] = v19;
  a3[6] = ((result + v22) >> 1) + (v24 | v25 & (v23 >> v16));
  return result;
}
#undef v20
#undef v21
#undef v22
#undef v23


// ---- 10016960 sub_10016960
int __cdecl sub_10016960(int a1, unsigned int a2, _WORD *a3, int a4)
{
  char frame_[16] __attribute__((aligned(8)));
#define v22 (*(int *)(frame_ + 0))
#define v23 (*(int *)(frame_ + 4))
#define v24 (*(int *)(frame_ + 8))
#define v25 (*(int *)(frame_ + 12))
  int v4; // eax
  int v5; // edx
  int v6; // ebx
  int v7; // esi
  int v8; // edi
  char v9; // cl
  int v10; // eax
  char v11; // cl
  int v12; // eax
  int v14; // ebx
  int v15; // edi
  int v16; // edx
  char v17; // cl
  int v18; // edi
  int v19; // esi
  int v20; // eax




  int v26; // [esp+24h] [ebp+4h]
  int v27; // [esp+28h] [ebp+8h]
  int v28; // [esp+2Ch] [ebp+Ch]

  v4 = 4 * a1;
  v25 = a1 << 15;
  v5 = a1 << 21;
  v6 = 8 * a2;
  v7 = a2 << 12;
  v24 = (a1 << 29) | (a2 >> 3);
  v8 = a2 << 18;
  v23 = a2 << 26;
  v9 = 19 - dword_10035C40;
  v27 = dword_100358C8;
  v26 = dword_100358CC;
  if ( dword_10035C40 == 4 )
    v10 = (__int16)(v4 >> 15);
  else
    v10 = v4 >> v9;
  v11 = v9 + 4;
  v12 = dword_100358CC | dword_100358C8 & v10;
  a3[7] = v12;
  v22 = v12;
  v14 = ((a4 + v12) >> 1) + (v26 | v27 & (v6 >> v11++));
  a3[3] = v14;
  v15 = v8 >> v11;
  v16 = v5 >> v11;
  v17 = v11 + 2;
  v18 = ((v14 + a4) >> 1) + (v26 | v27 & v15);
  a3[1] = v18;
  v28 = ((v14 + v12) >> 1) + (v26 | v27 & v16);
  a3[5] = v28;
  *a3 = ((v18 + a4) >> 1) + (v26 | (v23 >> v17));
  v19 = ((v14 + v18) >> 1) + (v26 | v27 & (v7 >> v17));
  if ( v19 > 0x7FFF )
    LOWORD(v19) = 0x7FFF;
  a3[2] = v19;
  v20 = ((v28 + v14) >> 1) + (v26 | v27 & (v24 >> v17));
  if ( v20 > 0x7FFF )
    LOWORD(v20) = 0x7FFF;
  a3[4] = v20;
  a3[6] = ((v22 + v28) >> 1) + (v26 | v27 & (v25 >> v17));
  return v22;
}
#undef v22
#undef v23
#undef v24
#undef v25


// ---- 10016df0 sub_10016DF0
int __cdecl sub_10016DF0(int a1)
{
  int result; // eax

  if ( a1 >= 0 )
  {
    dword_100358C8 = -1 << a1;
    dword_100358CC = 1 << a1 >> 1;
    return -1 << a1;
  }
  else
  {
    dword_100358C8 = -1;
    dword_100358CC = 0;
  }
  return result;
}

// ---- 100022d0 sub_100022D0
int (__cdecl *__cdecl sub_100022D0(int a1, int a2))(int, int)
{
  int (__cdecl *result)(int, int); // eax

  result = dword_10022F34;
  if ( dword_10022F34 != nullptr )
  {
    ((int (*)())(uintptr_t)(unsigned)dword_10022F34)(a1, a2);
    return (int (__cdecl *)(int, int))sub_10006F40(a1, 0, 0);
  }
  return result;
}

// ---- 10002440 sub_10002440
char __cdecl sub_10002440(char a1)
{
  byte_10022F3C = a1;
  return a1;
}

// ---- 10002660 sub_10002660
int (__cdecl *sub_10002660())(int, int)
{
  int (__cdecl *result)(int, int); // eax

  result = (int (__cdecl *)(int, int))dword_10022F48;
  if ( dword_10022F48 != 0 )
  {
    LOWORD(result) = word_10022F4C;
    result = sub_100022D0(3, (int)result);
    dword_10022F48 = 0;
  }
  return result;
}

// ---- 100029e0 sub_100029E0
int (__cdecl *sub_100029E0())(int, int)
{
  int (__cdecl *result)(int, int); // eax

  result = (int (__cdecl *)(int, int))dword_10022F80;
  if ( dword_10022F80 != 0 )
  {
    LOWORD(result) = word_10022F88;
    result = sub_100022D0(5, (int)result);
    dword_10022F80 = 0;
  }
  return result;
}

// ---- 10003390 sub_10003390
int __cdecl sub_10003390(int a1)
{
  char frame_[48] __attribute__((aligned(8)));
#define v17 (*(unsigned int *)(frame_ + 4))
#define v18 (*(int *)(frame_ + 8))
#define v19 (*(char *)(frame_ + 12))
#define v20 (*(int *)(frame_ + 16))
#define v21 (*(int *)(frame_ + 20))
#define v22 (*(int *)(frame_ + 24))
#define v23 (*(int *)(frame_ + 28))
#define v24 (*(int *)(frame_ + 32))
#define v25 (*(int *)(frame_ + 36))
#define v26 (*(unsigned int *)(frame_ + 40))
#define v27 (*(char *)(frame_ + 44))
  int v1; // esi
  int v3; // edi
  int v4; // ebx
  _DWORD *v5; // esi
  unsigned int v6; // ebx
  int v7; // edi
  char v8; // bp
  BOOL v9; // eax
  int v10; // eax
  int v11; // edi
  _DWORD *v12; // esi
  int v13; // ebp
  int v14; // eax
  int v15; // ebx
  unsigned int v16; // ebx












  if ( byte_10022F98 != 0 )
    return 0;
  v1 = sub_10006E60(5);
  v22 = v1;
  if ( v1 == 0 )
    return -12;
  if ( sub_10003890() == 0 )
  {
    sub_1000D570();
    return -7;
  }
  v3 = *(_DWORD *)(v1 + 8) & 7;
  v4 = HIWORD(*(_DWORD *)(v1 + 8));
  v20 = v3;
  v25 = v4;
  v5 = (_DWORD *)(v1 + 4 * ((v3 + 1) >> 1) + 12);
  v24 = 12 * v3 * sub_10006C90() / 4;
  v26 = (unsigned int)(12 * (sub_10006C90() + 357913941)) >> 2;
  sub_100038F0(v4);
  if ( a1 == 4 )
    v20 = 1;
  if ( v4 <= 0 )
  {
LABEL_36:
    byte_10022F98 = 1;
    byte_10022FAC = (&byte_1001D1B8)[(char)sub_10006CC0()];
    return 0;
  }
  while ( 2 )
  {
    v6 = v5[1];
    v7 = *v5 & 3;
    v8 = (*v5 & 4) != 0;
    v9 = (*v5 & 8) != 0;
    v5 += 2;
    v18 = v7;
    v27 = v8;
    v17 = v6;
    if ( v7 != 0 )
    {
      v16 = v6 >> 4;
      v21 = 127;
      v19 = 1;
      if ( v9 )
      {
        if ( v16 != 0 && v16 != sub_10006CE0() )
        {
          if ( v7 == 1 )
            sub_10006DB0(v8);
          else
            sub_10006DD0(v8);
          v5 += v24;
          goto LABEL_35;
        }
        v18 = 0;
        v21 = 0;
        v19 = 0;
      }
      v7 = v18;
      v5 += v24;
      goto LABEL_34;
    }
    v10 = 0;
    v21 = 0;
    v19 = 0;
    v23 = 0;
    if ( v20 <= 0 )
      goto LABEL_24;
    do
    {
      v11 = *v5 >> 2;
      v12 = v5 + 1;
      v13 = *(_DWORD *)(v22 + 4 * v11 + 8);
      if ( v10 != 1 && v13 != v6 )
      {
        if ( a1 != 1 )
          goto LABEL_21;
        v14 = *(_WORD *)(v22 + 4 * (*v12 >> 2));
        v15 = *((_WORD *)v12 + 2);
        if ( (_WORD)v14 >> 1 >= (unsigned int)(_WORD)v15 )
        {
          if ( v13 != 16 * sub_10006CE0() )
            v13 = *(_DWORD *)(v22 + 4 * v11 + 20);
          if ( v17 + v15 != v13 )
          {
LABEL_21:
            v18 = 16;
            v19 = 1;
          }
        }
        else if ( v13 + v14 - v15 != v17 )
        {
          goto LABEL_21;
        }
      }
      v6 = v17;
      v5 = &v12[v26];
      v10 = ++v23;
    }
    while ( v23 < v20 );
    v8 = v27;
    v7 = v18;
LABEL_24:
    v16 = v6 >> 4;
LABEL_34:
    if ( sub_100039A0(v16, v21, v7, v8, v19) != 0 )
    {
LABEL_35:
      if ( --v25 <= 0 )
        goto LABEL_36;
      continue;
    }
    return -7;
  }
}
#undef v17
#undef v18
#undef v19
#undef v20
#undef v21
#undef v22
#undef v23
#undef v24
#undef v25
#undef v26
#undef v27


// ---- 100039a0 sub_100039A0
int __cdecl sub_100039A0(int a1, int a2, int a3, char a4, char a5)
{
  int v5; // esi
  int result; // eax
  int i; // eax
  char v8; // dl

  v5 = dword_10022FC4;
  if ( dword_10022FC4 == 0 )
    return 0;
  for ( i = *(int *)(dword_10022FC4 + 188); i != 0; i = *(int *)(i + 188) )
    v5 = i;
  result = sub_10003910();
  if ( result != 0 )
  {
    v8 = a3;
    if ( a3 == 16 )
    {
      *(_BYTE *)(result + 15) = 1;
      v8 = 0;
    }
    *(_BYTE *)(result + 12) = v8;
    *(int *)result = a1;
    *(int *)(result + 4) = a1;
    *(int *)(result + 8) = a2;
    *(_BYTE *)(result + 16) = a5;
    *(_BYTE *)(result + 13) = a4;
    *(_BYTE *)(result + 14) = 0;
    *(int *)(result + 192) = v5;
    *(int *)(result + 188) = 0;
    *(int *)(v5 + 188) = result;
  }
  return result;
}

// ---- 10003b50 sub_10003B50
int __cdecl sub_10003B50(int a1, int a2, char a3, char a4, int a5)
{
  int result; // eax
  int v6; // ecx

  if ( a5 == 0 )
    return sub_100039A0(a1, 0, a2, a3, 1);
  result = sub_10003910();
  if ( result != 0 )
  {
    v6 = a2;
    if ( a2 == 16 )
    {
      *(_BYTE *)(result + 15) = 1;
      v6 = 0;
    }
    *(_BYTE *)(result + 12) = v6;
    *(_DWORD *)result = a1;
    *(_DWORD *)(result + 4) = a1;
    *(_BYTE *)(result + 16) = 1;
    *(_BYTE *)(result + 13) = a3;
    *(_DWORD *)(result + 8) = v6 != 0 ? 0x7F : 0;
    *(_BYTE *)(result + 14) = a4;
    *(_DWORD *)(result + 192) = *(_DWORD *)(a5 + 192);
    *(_DWORD *)(result + 188) = a5;
    *(_DWORD *)(*(_DWORD *)(a5 + 192) + 188) = result;
    *(_DWORD *)(a5 + 192) = result;
  }
  return result;
}

// ---- 10004140 sub_10004140
int sub_10004140()
{
  return 0;
}

// ---- 10004180 sub_10004180
int __cdecl sub_10004180(int a1, int a2, int a3)
{
  if ( a2 <= 1 )
    return sub_1000DAC0(a2, a3, a1 + 1);
  else
    return 0;
}

// ---- 100052f0 sub_100052F0
int __cdecl sub_100052F0(unsigned int a1)
{
  if ( a1 > 2 )
    return 0;
  dword_10023080 = a1;
  return 1;
}

// ---- 10005bd0 sub_10005BD0
int sub_10005BD0()
{
  dword_100230FC = -3;
  return 0;
}

// ---- 10006340 sub_10006340
int (__cdecl *sub_10006340())(int, int)
{
  int v0; // eax
  int v1; // ecx
  int (__cdecl *result)(int, int); // eax
  int v3; // edx

  v0 = sub_10006ED0(5);
  if ( v0 != 0 )
  {
    LOWORD(v0) = dword_1002008C;
    sub_100022D0(5, v0);
  }
  if ( sub_10006ED0(7) != 0 )
  {
    LOWORD(v1) = dword_1002008C;
    sub_100022D0(7, v1);
  }
  result = (int (__cdecl *)(int, int))sub_10006ED0(3);
  if ( result != nullptr )
  {
    LOWORD(v3) = dword_1002008C;
    return sub_100022D0(3, v3);
  }
  return result;
}

// ---- 10006790 sub_10006790
int sub_10006790()
{
  sub_10002D10();
  dword_100230FC = -1;
  dword_10023104 = 0;
  byte_100230B0 = 0;
  byte_100230F9 = 0;
  return 0;
}

// ---- 10006db0 sub_10006DB0
char __cdecl sub_10006DB0(char a1)
{
  byte_1002009C = a1;
  return a1;
}

// ---- 10006dd0 sub_10006DD0
char __cdecl sub_10006DD0(char a1)
{
  byte_1002009D = a1;
  return a1;
}

// ---- 100071b0 sub_100071B0
int (__cdecl *sub_100071B0())(int, int)
{
  int v0; // ecx
  int (__cdecl *result)(int, int); // eax

  sub_100071E0();
  result = (int (__cdecl *)(int, int))dword_10023128;
  if ( dword_10023128 != 0 )
  {
    LOWORD(v0) = *(_WORD *)(dword_10023138 + 12);
    result = sub_100022D0(7, v0);
    dword_10023128 = 0;
  }
  return result;
}

// ---- 10007c80 sub_10007C80
int __cdecl sub_10007C80(int a1, int a2)
{
  char frame_[16] __attribute__((aligned(8)));
#define v11 (*(double *)(frame_ + 0))
  char v2; // cl
  double v3; // st7
  double v4; // st6
  double v5; // st5
  double v6; // st4
  _BYTE v8; // c0
  _BYTE v9; // c3


  v2 = 69;
  v11 = (double)*(_WORD *)(dword_10023138 + 14) * 0.01;
  v3 = v11 * 1.0293022;
  v4 = v11 * 0.9715319757404579;
  v5 = v11;
  v6 = (double)dword_10023120 / ((double)a1 * 0.0625);
  if ( (v8 | v9) != 0 )
  {
    do
    {
      if ( v6 > v4 && v6 < v3 )
        break;
      v3 = v3 * 0.9438743130017891;
      v4 = v4 * 0.9438743130017891;
      v5 = v5 * 0.9438743130017891;
      --v2;
    }
    while ( v2 != 0 );
  }
  else
  {
    do
    {
      if ( v6 > v4 && v6 < v3 )
        break;
      v3 = v3 * 1.059463094;
      v4 = v4 * 1.059463094;
      v5 = v5 * 1.059463094;
      ++v2;
    }
    while ( v2 != 127 );
  }
  *(_BYTE *)a2 = v2;
  *(double *)(a2 + 8) = __FYL2X__(v6 / v5, 0.6931471805599453094) * 1200.0 / __FYL2X__(2.0, 0.6931471805599453094);
  return a2;
}
#undef v11


// ---- 10008300 sub_10008300
int __cdecl sub_10008300(int a1)
{
  int v1; // ecx
  int result; // eax

  if ( dword_10023184 > 16 * a1 )
    return dword_10023174;
  v1 = dword_1002317C;
  do
  {
    result = sub_100083D0(v1);
    dword_10023174 = result;
    dword_10023184 += result;
    if ( dword_1002317C >= dword_10023178 - 1 )
      break;
    v1 = ++dword_1002317C;
  }
  while ( dword_10023184 <= 16 * a1 );
  return result;
}

// ---- 10008bb0 sub_10008BB0
int __cdecl sub_10008BB0(int a1, int a2, int a3, int a4, int a5, int a6, int a7, int a8)
{
  int result; // eax

  dword_10065C90 = a8;
  dword_100232B4 = a1;
  dword_10065CA8 = a2;
  dword_10065CAC = a3;
  dword_10065C94 = sub_1000D3B0(a4 << 15, 10);
  dword_10065CA4 = sub_1000D3B0(a5 << 15, 10);
  result = sub_1000D3B0(a6 << 15, 10000);
  dword_10065C80 = result;
  dword_10065CB4 = a7;
  return result;
}

// ---- 10008c60 sub_10008C60
int __cdecl sub_10008C60(int a1)
{
  dword_100232BC = a1;
  return a1;
}

// ---- 1000a3d0 sub_1000A3D0
double __cdecl sub_1000A3D0(int a1)
{
  if ( a1 < 0 || a1 >= dword_10029700 )
    return (double)0;
  else
    return (double)*(__int16 *)(dword_10035768 + 4 * a1);
}

// ---- 1000b770 sub_1000B770
int __cdecl sub_1000B770(int a1)
{
  int result; // eax

  result = dword_10065CB0;
  if ( *(int *)(dword_10065CB0 + 4) < 16 * a1 )
  {
    while ( 1 )
    {
      result = *(int *)(result + 12);
      if ( result == 0 )
        break;
      if ( *(int *)(result + 4) >= 16 * a1 )
        return result;
    }
    return dword_1002F73C;
  }
  return result;
}

// ---- 1000b7a0 sub_1000B7A0
int __cdecl sub_1000B7A0(int a1, int a2, double *a3)
{
  char frame_[16] __attribute__((aligned(8)));
#define v8 (*(int *)(frame_ + 0))
#define v9 (*(double *)(frame_ + 0))
#define v10 (*(int *)(frame_ + 12))
  int v3; // ebx
  int v4; // eax
  int v5; // edi
  int v6; // esi




  v3 = 0;
  v8 = 0;
  v4 = a1;
  if ( a1 == a2 )
  {
LABEL_6:
    v5 = 1;
    *a3 = sub_1000B850(a1, a2, 0);
    v6 = *(int *)(a1 + 12);
    v10 = 1;
    if ( v3 >= 1 )
    {
      v9 = (double)v8;
      do
      {
        ++v5;
        *(int *)(v6 + 4) += sub_1000B3F0((double)v10 * *a3 / v9);
        v6 = *(int *)(v6 + 12);
        v10 = v5;
      }
      while ( v5 <= v3 );
    }
    return 1;
  }
  else
  {
    while ( v4 != 0 && *(_BYTE *)v4 == 7 )
    {
      v4 = *(int *)(v4 + 12);
      ++v3;
      if ( v4 == a2 )
      {
        v8 = v3;
        goto LABEL_6;
      }
    }
    return 0;
  }
}
#undef v8
#undef v9
#undef v10


// ---- 1000b850 sub_1000B850
double __cdecl sub_1000B850(int a1, int *a2, int a3)
{
  char frame_[40] __attribute__((aligned(8)));
#define v28 (*(int *)(frame_ + 0))
#define v29 (*(int *)(frame_ + 0))
#define v30 (*(int *)(frame_ + 4))
#define v31 (*(double *)(frame_ + 8))
#define v32 (*(int *)(frame_ + 16))
#define v33 (*(double *)(frame_ + 16))
#define v34 (*(double *)(frame_ + 24))
#define v35 (*(double *)(frame_ + 24))
#define v36 (*(double *)(frame_ + 32))
  int v3; // edx
  int v4; // eax
  int v5; // esi
  int v6; // ebx
  int v7; // ecx
  double v8; // st7
  int v9; // esi
  int v10; // ecx
  int v11; // edi
  int v12; // ebx
  int v13; // ebx
  double v14; // st7
  double *v15; // ebx
  double *v16; // edi
  double *v17; // eax
  double v18; // st7
  double v19; // st6
  double v20; // st5
  double v21; // st4
  double v23; // st6
  _BYTE v24; // c0
  _BYTE v25; // c3
  double v26; // st7










  v3 = a2[2];
  v4 = a2[1];
  v34 = 1.0e15;
  v30 = -1;
  if ( v3 != 0 )
    v5 = v4 - *(int *)(v3 + 4);
  else
    v5 = *(int *)(a2[3] + 4) - v4;
  v6 = 0;
  v7 = *(int *)(a1 + 4);
  dword_10065C98 = (int)&unk_1004DC80;
  v8 = (double)v7;
  v32 = v7 >> 4;
  v9 = v5 >> 4;
  v10 = a3 + (v4 >> 4);
  v36 = v8 * 0.0625 - (double)v32;
  v11 = v9 / 4;
  v28 = v10;
  dword_10065CA0 = (int)&unk_10035C68 + 8 * (v9 / 4);
  v31 = (double)v4 * 0.0625 - (double)(v4 >> 4);
  if ( v9 > 0 )
  {
    do
    {
      *(double *)(dword_10065C98 + 8 * v6) = sub_1000A5B0(v6 + v32);
      ++v6;
    }
    while ( v6 < v9 );
    v10 = v28;
  }
  v12 = -1 - v11;
  if ( -1 - v11 < v11 + v9 + 1 )
  {
    v29 = v12 + v10;
    do
      *(double *)(dword_10065CA0 + 8 * v12++) = sub_1000A5B0(v29++);
    while ( v12 < v11 + v9 + 1 );
  }
  v13 = v9 / -4;
  if ( v9 / -4 < v9 / 4 )
  {
    do
    {
      v14 = sub_1000BAD0(dword_10065C98, dword_10065CA0 + 8 * v13, v9);
      if ( v14 < v34 )
      {
        v34 = v14;
        v30 = v13;
      }
      ++v13;
    }
    while ( v13 < v11 );
  }
  v15 = (double *)dword_10065C98;
  v16 = (double *)(dword_10065CA0 + 8 * v30);
  v33 = sub_1000BAD0(dword_10065C98, v16 - 1, v9) - v34;
  v35 = sub_1000BAD0(v15, v16 + 1, v9) - v34;
  v17 = v16 + 1;
  if ( v33 <= v35 )
    v17 = v16 - 1;
  v18 = 0.0;
  v19 = 0.0;
  if ( v9 <= 0 )
    goto LABEL_28;
  do
  {
    v20 = *v17 - *v16;
    v21 = *v16++ - *v15++;
    ++v17;
    --v9;
    v18 = v18 + v21 * v20;
    v19 = v19 + v20 * v20;
  }
  while ( v9 != 0 );
  if ( v18 == 0.0 )
    goto LABEL_28;
  v23 = v18 / v19;
  if ( (v24 | v25) != 0 )
  {
    v26 = v23;
    if ( v23 >= -1.0 )
    {
      if ( v23 > 0.0 )
LABEL_28:
        v26 = 0.0;
    }
    else
    {
      v26 = -1.0;
    }
  }
  else
  {
    v26 = -v23;
    if ( v26 <= 1.0 )
    {
      if ( v26 < 0.0 )
        v31 = 0.0;
    }
    else
    {
      v26 = 1.0;
    }
  }
  return v26 + v36 + (double)v30 - v31;
}
#undef v28
#undef v29
#undef v30
#undef v31
#undef v32
#undef v33
#undef v34
#undef v35
#undef v36


// ---- 1000bad0 sub_1000BAD0
double __cdecl sub_1000BAD0(double *a1, double *a2, int a3)
{
  int v3; // edx
  double result; // st7
  double v7; // st6

  v3 = a3;
  result = 0.0;
  if ( a3 > 0 )
  {
    do
    {
      v7 = *a1++ - *a2++;
      --v3;
      result = result + v7 * v7;
    }
    while ( v3 != 0 );
  }
  return result;
}

// ---- 1000bf20 sub_1000BF20
int __cdecl sub_1000BF20(int a1, int a2)
{
  int result; // eax

  result = 2 * a1;
  if ( 2 * a1 >= a2 )
  {
    if ( a1 <= 2 * a2 )
      return 0;
    else
      return a1 >> 1;
  }
  return result;
}

// ---- 1000bf50 sub_1000BF50
int __cdecl sub_1000BF50(int a1, int a2, int a3)
{
  int v3; // ebp
  int v4; // esi
  int v5; // edi
  int v6; // eax
  int v7; // ebx
  int result; // eax

  v3 = a1;
  a1 = (a1 + 8) >> 4;
  v4 = 0;
  v5 = sub_1000C040(a1) >= 0 ? 1 : -1;
  v6 = sub_1000C040(a1);
  v7 = a2;
  if ( v5 * v6 >= 0 )
  {
    do
    {
      if ( v4 >= 882 )
        break;
      a1 += v7;
      if ( sub_1000C060(&a1) == 0 )
        break;
      ++v4;
    }
    while ( v5 * sub_1000C040(a1) >= 0 );
  }
  for ( ; v5 * sub_1000C040(a1) <= 0; ++v4 )
  {
    if ( v4 >= 882 )
      break;
    a1 += v7;
    if ( sub_1000C060(&a1) == 0 )
      break;
  }
  result = a3;
  if ( a3 < v4 << 16 && v4 < 882 )
  {
    result = (16 * a1 - v3) << 12;
    if ( ((16 * a1 - v3) & 0x80000) != 0 )
      return -4096 * (16 * a1 - v3);
  }
  return result;
}

// ---- 1000c060 sub_1000C060
int __cdecl sub_1000C060(int *a1)
{
  if ( *a1 >= 0 )
  {
    if ( *a1 <= dword_10029700 - 1 )
    {
      return 1;
    }
    else
    {
      *a1 = dword_10029700 - 1;
      return 0;
    }
  }
  else
  {
    *a1 = 0;
    return 0;
  }
}

// ---- 1000d0f0 sub_1000D0F0
int __cdecl sub_1000D0F0(int a1)
{
  int v1; // eax
  int v2; // ecx

  v1 = *(int *)(a1 + 8);
  v2 = *(int *)(a1 + 12);
  if ( v1 != 0 )
    *(int *)(v1 + 12) = v2;
  else
    dword_10065CB0 = *(int *)(a1 + 12);
  if ( v2 != 0 )
    *(int *)(v2 + 8) = v1;
  else
    dword_1002F73C = v1;
  return --dword_10065C8C;
}

// ---- 1000d500 sub_1000D500
int __cdecl sub_1000D500(int a1)
{
  dword_10029720 = a1;
  return a1;
}

// ---- 1000d510 sub_1000D510
int __cdecl sub_1000D510(float a1)
{
  flt_100232B8 = a1;
  return LODWORD(a1);
}

// ---- 1000dfb0 sub_1000DFB0
void __cdecl sub_1000DFB0(int a1, _WORD *a2, int a3)
{
  double v3; // st7
  _WORD *v4; // esi
  int i; // ebx
  double v6; // st6

  v3 = 0.0;
  if ( a3 > 0 )
  {
    v4 = a2;
    for ( i = a3; i != 0; --i )
    {
      v6 = (double)*(__int16 *)((char *)v4 + a1 - (int)a2) - v3;
      if ( v6 <= 32767.0 )
      {
        if ( v6 >= -32768.0 )
          *v4 = (__int64)v6;
        else
          *v4 = 0x8000;
      }
      else
      {
        *v4 = 0x7FFF;
      }
      ++v4;
      v3 = v3 + v6 * 0.427;
    }
  }
}

// ---- 1000fb30 sub_1000FB30
int sub_1000FB30()
{
  char frame_[88] __attribute__((aligned(8)));
#define v25 (*(int *)(frame_ + 0))
#define v26 (*(unsigned int *)(frame_ + 4))
#define v27 (*(int *)(frame_ + 8))
#define v28 (*(int *)(frame_ + 12))
#define v29 (*(int *)(frame_ + 16))
#define v30 (*(int *)(frame_ + 20))
#define v31 (*(int *)(frame_ + 24))
#define i (*(int *)(frame_ + 28))
#define v33 (*(int *)(frame_ + 28))
#define v34 (*(int *)(frame_ + 32))
#define v35 (*(int *)(frame_ + 44))
#define v36 ((int *)(frame_ + 48))
#define v38 (*(int *)(frame_ + 60))
#define v39 (*(int *)(frame_ + 64))
#define v40 (*(int *)(frame_ + 68))
#define v41 (*(int *)(frame_ + 72))
#define v42 (*(int *)(frame_ + 76))
#define v43 (*(int *)(frame_ + 80))
#define v44 (*(unsigned int *)(frame_ + 84))
  signed int v0; // esi
  signed int v1; // eax
  unsigned int v2; // ebp
  int v3; // esi
  int v4; // ebx
  int v5; // edi
  int result; // eax
  int v7; // ebp
  _WORD *v8; // ecx
  __int16 *v9; // eax
  _WORD *v10; // edx
  __int16 v11; // bp
  __int16 *v12; // eax
  __int16 v13; // bp
  int v14; // esi
  int v15; // ebp
  int v16; // edi
  int v17; // esi
  int *v18; // ebx
  int v19; // edi
  int v20; // eax
  int v21; // eax
  int v22; // ecx
  __int16 *v23; // eax
  __int16 v24; // si












  _WORD *v37; // [esp+48h] [ebp-20h]








  v28 = dword_100357BC;
  if ( dword_100357F0 == 0 || dword_10065CB8 == 0 )
    return -2;
  v30 = *(int *)(dword_100357F0 + 4);
  v0 = sub_1000EEC0(1, 1);
  v1 = sub_1000EEC0(7, 1);
  if ( v0 >= v1 )
  {
    v26 = v0 & 0xFFFFFFFE;
    v2 = v0 & 0xFFFFFFFE;
  }
  else
  {
    LOBYTE(v1) = v1 & 0xFE;
    v2 = v1;
    v26 = v1;
  }
  v3 = v2 << 6;
  v4 = 3 * v2 + 4096;
  v27 = v4;
  v5 = sub_100059E0(2 * (v4 + (v2 << 6) * dword_100357BC));
  v31 = v5;
  if ( v5 == 0 )
    return -1;
  if ( v3 + v30 >= dword_100357DC )
    v3 = dword_100357DC - *(int *)(dword_100357F0 + 4);
  if ( v3 <= 0 )
  {
    dword_100357B4 = 0;
  }
  else
  {
    v7 = 2 * v30;
    v8 = (_WORD *)(v5 + 2 * v4);
    if ( dword_100357BC == 1 )
    {
      sub_100102F0(v5 + 2 * v4, v7 + dword_100357E0, v3);
    }
    else
    {
      v9 = (__int16 *)(v7 + 2 * v30 + dword_100357E0);
      v10 = &v8[v3];
      for ( i = v3; i != 0; --i )
      {
        v11 = *v9;
        v12 = v9 + 1;
        *v8++ = v11;
        v13 = *v12;
        v9 = v12 + 1;
        *v10++ = v13;
      }
    }
    result = OctDivide(v3);
    if ( result < 0 )
      return result;
    v2 = v26;
    dword_100357B4 = v3;
  }
  sub_1000E290();
  v33 = sub_100059E0(4 * v4);
  if ( v33 == 0 )
    return -1;
  v14 = sub_100059E0(40 * v2);
  v35 = v14;
  if ( v14 == 0 )
    return -1;
  v39 = v33;
  v43 = v28;
  v37 = nullptr;
  v38 = v5;
  v40 = v14;
  v41 = v14;
  v42 = dword_100357B8;
  v44 = v2;
  v25 = 0;
  if ( dword_100357BC > 0 )
  {
    do
    {
      v15 = 0;
      sub_10010340(v5, v4);
      if ( v30 > 0 )
      {
        v29 = 0;
        while ( 1 )
        {
          v16 = v15 + 4096;
          if ( v15 + 4096 >= dword_100357DC )
            v17 = dword_100357DC - v15;
          else
            v17 = 4096;
          sub_10010360(v33, v4);
          v34 = v17 >> 6;
          v18 = (int *)sub_1000E300(6);
          v37 = nullptr;
          if ( v18 != nullptr )
          {
            do
            {
              v19 = *(char *)v18 - 1;
              if ( v25 != 0 )
                v20 = v18[3];
              else
                v20 = v18[2];
              v36[0] = v20;
              if ( v20 != 0 )
              {
                v36[0] = v20 + 2 * v28 * (v15 >> v19);
              }
              else
              {
                sub_10010340(v31, v27);
                v36[0] = v31 + 2 * v26;
              }
              if ( v19 == 2 )
              {
                if ( v25 != 0 )
                  v21 = *(int *)(dword_100357F0 + 12);
                else
                  v21 = *(int *)(dword_100357F0 + 8);
                v37 = (_WORD *)(v29 + v21);
                v36[1] = v29 + v21;
                sub_10010340(v31, v27);
              }
              v34 = sub_1000F680(v15, v19, v36, v34);
              if ( sub_1000F980(v15, v36, v34) == 0 )
                break;
              v18 = (int *)v18[4];
            }
            while ( v18 != nullptr );
            v16 = v15 + 4096;
          }
          v15 = v16;
          v29 += v28 << 13;
          if ( v16 >= v30 )
            break;
          v4 = v27;
        }
        v5 = v31;
        v4 = v27;
      }
      v22 = dword_100357B4;
      if ( dword_100357B4 > 0 )
      {
        v23 = (__int16 *)(v5 + 2 * (v4 + v25 * dword_100357B4));
        do
        {
          v24 = *v23++;
          *v37 = v24;
          --v22;
          v37 += v28;
        }
        while ( v22 != 0 );
      }
      ++v25;
    }
    while ( v25 < dword_100357BC );
    v14 = v35;
  }
  sub_10005A20(v5);
  sub_10005A20(v33);
  sub_10005A20(v14);
  return 1;
}
#undef v25
#undef v26
#undef v27
#undef v28
#undef v29
#undef v30
#undef v31
#undef i
#undef v33
#undef v34
#undef v35
#undef v36
#undef v38
#undef v39
#undef v40
#undef v41
#undef v42
#undef v43
#undef v44


// ---- 10015450 sub_10015450
int sub_10015450()
{
  return 1;
}

// ---- 10015760 sub_10015760
int __cdecl sub_10015760(_BYTE *a1, __int16 *a2)
{
  char frame_[16] __attribute__((aligned(8)));
#define v9 (*(int *)(frame_ + 4))
#define v10 (*(int *)(frame_ + 8))
#define v11 (*(int *)(frame_ + 12))
  int v2; // ebp
  int v3; // edx
  int v4; // edi
  int v5; // ecx
  unsigned int v6; // ebx
  unsigned int v7; // ecx




  v2 = (dword_100358C4 >> 1) | (dword_100358C0 >> 1) & a2[7];
  v11 = ((dword_100358C0 >> 1) & a2[3]) << 16;
  v9 = ((dword_100358C0 >> 1) & a2[1]) << 16;
  v3 = 2 * (dword_100358C0 >> 1);
  v10 = (v3 & a2[2]) << 16;
  v4 = (v3 & a2[4]) << 16;
  v5 = *a2;
  v6 = (16 * (_WORD)(v3 & a2[6]))
     | (((((dword_100358C0 >> 1) & a2[7]) << 16)
       | (((((dword_100358C0 >> 1) & a2[5]) << 16) | ((v3 & a2[4]) << 8) & 0xFFFFFFu) >> 15)) >> 4);
  *a1 = HIBYTE(v6);
  a1[4] = BYTE1(v6);
  a1[5] = v6;
  a1[1] = BYTE2(v6);
  v7 = (32 * v4) | ((v11 | ((v10 | ((v9 | ((v3 & v5) << 8) & 0xFFFFFFu) >> 7)) >> 8)) >> 2);
  a1[8] = HIBYTE(v7);
  a1[9] = BYTE2(v7);
  a1[12] = BYTE1(v7);
  a1[13] = v7;
  return v2;
}
#undef v9
#undef v10
#undef v11


// ---- 10015860 sub_10015860
int __cdecl sub_10015860(_BYTE *a1, __int16 *a2, int a3)
{
  char frame_[24] __attribute__((aligned(8)));
#define v13 (*(int *)(frame_ + 4))
#define v14 (*(int *)(frame_ + 8))
#define v15 (*(int *)(frame_ + 12))
#define v16 (*(int *)(frame_ + 16))
#define v17 (*(int *)(frame_ + 20))
  int v3; // ebx
  int v4; // edi
  int v5; // ebp
  unsigned int v6; // esi
  int v7; // eax
  int v8; // edx
  char v9; // cl
  unsigned int v10; // ebx
  unsigned int v11; // ecx





  unsigned int v18; // [esp+30h] [ebp+Ch]

  v14 = dword_100358C0;
  v3 = dword_100358C4 | dword_100358C0 & a2[1];
  v4 = dword_100358C4 | dword_100358C0 & a2[3];
  v5 = dword_100358C4 | dword_100358C0 & a2[5];
  v13 = dword_100358C4 | dword_100358C0 & a2[7];
  v6 = sub_10016220(*a2, v3 + a3, 6);
  v16 = sub_10016220(a2[2], v3 + v4, 6);
  v18 = sub_10016220(a2[4], v4 + v5, 6);
  v7 = sub_10016220(a2[6], v13 + v5, 6);
  v8 = v14;
  v9 = 24 - dword_100358BC + 1;
  v17 = (v14 & v4) << (24 - dword_100358BC);
  v15 = (v14 & v3) << (24 - dword_100358BC);
  v10 = ((v14 & v13) << (24 - dword_100358BC))
      | ((((((v14 & v5) << (24 - dword_100358BC)) | ((v8 & v18) << v9 >> 8)) >> 7) | ((v8 & v7) << v9)) >> 8);
  *a1 = v10 >> 28;
  a1[1] = v10 >> 20;
  a1[4] = v10 >> 12;
  a1[5] = v10 >> 4;
  v11 = (32 * ((v8 & v18) << v9)) | ((v17 | ((((v8 & v16) << v9) | ((v15 | ((v8 & v6) << v9 >> 8)) >> 7)) >> 8)) >> 2);
  a1[13] = v11;
  a1[8] = HIBYTE(v11);
  a1[9] = BYTE2(v11);
  a1[12] = BYTE1(v11);
  return v13;
}
#undef v13
#undef v14
#undef v15
#undef v16
#undef v17


// ---- 10015f40 sub_10015F40
int __cdecl sub_10015F40(_BYTE *a1, __int16 *a2, int a3)
{
  char frame_[24] __attribute__((aligned(8)));
#define v14 (*(int *)(frame_ + 4))
#define v15 (*(int *)(frame_ + 8))
#define v16 (*(int *)(frame_ + 8))
#define v17 (*(int *)(frame_ + 12))
#define v18 (*(int *)(frame_ + 12))
#define v19 (*(int *)(frame_ + 16))
#define v20 (*(int *)(frame_ + 16))
#define v21 (*(int *)(frame_ + 20))
  int v4; // edi
  int v5; // ebp
  unsigned int v6; // esi
  int v7; // eax
  char v8; // cl
  int v9; // edx
  char v10; // cl
  unsigned int v11; // edx
  unsigned int v12; // ecx








  int v22; // [esp+2Ch] [ebp+8h]
  int v23; // [esp+30h] [ebp+Ch]
  unsigned int v24; // [esp+30h] [ebp+Ch]

  v4 = dword_100358C0;
  v5 = dword_100358C4 | dword_100358C0 & a2[7];
  v17 = sub_10016220(a2[3], a3 + v5, 8);
  v22 = v17 + ((a3 + v5) >> 1);
  v15 = sub_10016220(a2[1], a3 + v22, 6);
  v19 = v15 + ((a3 + v22) >> 1);
  v14 = sub_10016220(a2[5], v22 + v5, 6);
  v21 = v14 + ((v22 + v5) >> 1);
  v6 = sub_10016220(*a2, a3 + v19, 5);
  v20 = sub_10016220(a2[2], v22 + v19, 5);
  v23 = sub_10016220(a2[4], v22 + v21, 5);
  v7 = sub_10016220(a2[6], v5 + v21, 5);
  v8 = 18 - dword_100358BC + 7;
  v18 = (v4 & v17) << (18 - dword_100358BC + 5);
  v16 = (v4 & v15) << v8;
  v9 = (v4 & v14) << v8;
  v10 = 18 - dword_100358BC + 8;
  v24 = (v4 & v23) << v10;
  v11 = (((v4 & v5) << (18 - dword_100358BC)) | ((((v4 & v7) << v10) | ((v9 | (v24 >> 7)) >> 6)) >> 14)) >> 3;
  a1[5] = v11;
  *a1 = HIBYTE(v11);
  a1[1] = BYTE2(v11);
  a1[4] = BYTE1(v11);
  v12 = (4 * v24) | ((v18 | ((((v4 & v20) << v10) | ((v16 | ((v4 & v6) << v10 >> 7)) >> 6)) >> 9)) >> 4);
  a1[13] = v12;
  a1[8] = HIBYTE(v12);
  a1[9] = BYTE2(v12);
  a1[12] = BYTE1(v12);
  return v5;
}
#undef v14
#undef v15
#undef v16
#undef v17
#undef v18
#undef v19
#undef v20
#undef v21


// ---- 10016400 sub_10016400
int __cdecl sub_10016400(int a1, int a2, _WORD *a3)
{
  char frame_[8] __attribute__((aligned(8)));
#define v6 (*(int *)(frame_ + 4))
  int v3; // esi
  int v4; // ecx


  v3 = dword_100358C8 >> 1;
  v4 = dword_100358CC >> 1;
  v6 = (dword_100358CC >> 1) | (dword_100358C8 >> 1) & (__int16)(a1 >> 12);
  a3[7] = v6;
  a3[3] = v4 | v3 & ((unsigned int)a2 >> 14);
  a3[1] = v4 | v3 & (2 * a2);
  a3[5] = v4 | v3 & (a1 << 12 >> 9);
  LOWORD(v4) = 2 * v4;
  *a3 = v4 | (a2 << 17 >> 8);
  LOWORD(v3) = 2 * v3;
  a3[6] = v4 | v3 & (a1 >> 4);
  a3[2] = v4 | v3 & (a2 >> 6);
  a3[4] = v4 | v3 & (((unsigned int)a2 >> 21) | (a1 << 12 >> 1));
  return v6;
}
#undef v6


// ---- 100164d0 sub_100164D0
int __cdecl sub_100164D0(int a1, unsigned int a2, _WORD *a3, int a4)
{
  char frame_[24] __attribute__((aligned(8)));
#define v12 (*(int *)(frame_ + 4))
#define v13 (*(int *)(frame_ + 4))
#define v14 (*(int *)(frame_ + 8))
#define v15 (*(int *)(frame_ + 8))
#define v16 (*(int *)(frame_ + 12))
#define v17 (*(int *)(frame_ + 16))
#define v18 (*(int *)(frame_ + 20))
  int v4; // edx
  int v5; // ebx
  int v6; // esi
  int v7; // edi
  char v8; // cl
  int v9; // eax
  int v10; // ebx







  int v19; // [esp+28h] [ebp+4h]
  int v20; // [esp+2Ch] [ebp+8h]

  v4 = a1 << 12;
  v5 = a1 << 19;
  v6 = (a1 << 27) | (a2 >> 5);
  v14 = 4 * a2;
  v7 = a2 << 10;
  v12 = a2 << 17;
  v16 = a2 << 25;
  v8 = 24 - dword_10035C40;
  v20 = dword_100358C8;
  v9 = (16 * a1) >> (24 - dword_10035C40);
  v19 = dword_100358CC;
  v10 = v5 >> (24 - dword_10035C40);
  v18 = dword_100358CC | dword_100358C8 & v9;
  a3[7] = v18;
  v15 = v19 | v20 & (v14 >> v8);
  a3[3] = v15;
  v13 = v19 | v20 & (v12 >> v8);
  a3[1] = v13;
  ++v8;
  v17 = v19 | v20 & v10;
  a3[5] = v17;
  *a3 = ((a4 + v13) >> 1) + (v19 | (v16 >> v8));
  a3[2] = ((v15 + v13) >> 1) + (v19 | v20 & (v7 >> v8));
  a3[4] = ((v17 + v15) >> 1) + (v19 | v20 & (v6 >> v8));
  a3[6] = ((v18 + v17) >> 1) + (v19 | v20 & (v4 >> v8));
  return v18;
}
#undef v12
#undef v13
#undef v14
#undef v15
#undef v16
#undef v17
#undef v18


// ---- 10016af0 sub_10016AF0
int __cdecl sub_10016AF0(int a1, unsigned int a2, _WORD *a3, int a4)
{
  char frame_[16] __attribute__((aligned(8)));
#define v19 (*(int *)(frame_ + 0))
#define v20 (*(int *)(frame_ + 4))
#define v21 (*(int *)(frame_ + 8))
#define v22 (*(int *)(frame_ + 12))
  int v4; // edx
  int v5; // ebx
  int v6; // esi
  int v7; // edi
  int v8; // eax
  int v9; // ebx
  char v10; // cl
  int v11; // eax
  int v13; // edi
  int v14; // edx
  char v15; // cl
  int v16; // esi
  int v17; // edx




  int v23; // [esp+24h] [ebp+4h]
  int v24; // [esp+28h] [ebp+8h]
  int v25; // [esp+2Ch] [ebp+Ch]

  v22 = a1 << 17;
  v4 = a1 << 23;
  v5 = 16 * a2;
  v6 = a2 << 13;
  v7 = a2 << 19;
  v21 = (a1 << 30) | (a2 >> 2);
  v20 = a2 << 26;
  v24 = dword_100358C8;
  v8 = (8 * a1) >> (18 - dword_10035C40);
  v23 = dword_100358CC;
  v9 = v5 >> (18 - dword_10035C40 + 5);
  v10 = 18 - dword_10035C40 + 7;
  v19 = dword_100358CC | dword_100358C8 & v8;
  a3[7] = v19;
  v11 = ((a4 + v19) >> 1) + (v23 | v24 & v9);
  v13 = ((v11 + a4) >> 1) + (v23 | v24 & (v7 >> v10));
  a3[3] = v11;
  a3[1] = v13;
  v14 = ((v11 + v19) >> 1) + (v23 | v24 & (v4 >> v10));
  v15 = v10 + 1;
  v25 = v14;
  a3[5] = v14;
  *a3 = ((v13 + a4) >> 1) + (v23 | (v20 >> v15));
  v16 = ((v11 + v13) >> 1) + (v23 | v24 & (v6 >> v15));
  if ( v16 > 0x7FFF )
    LOWORD(v16) = 0x7FFF;
  a3[2] = v16;
  v17 = ((v14 + v11) >> 1) + (v23 | v24 & (v21 >> v15));
  if ( v17 > 0x7FFF )
    LOWORD(v17) = 0x7FFF;
  a3[4] = v17;
  a3[6] = ((v19 + v25) >> 1) + (v23 | v24 & (v22 >> v15));
  return v19;
}
#undef v19
#undef v20
#undef v21
#undef v22


// ---- 10016c60 sub_10016C60
int __cdecl sub_10016C60(int a1, unsigned int a2, _WORD *a3, int a4)
{
  char frame_[24] __attribute__((aligned(8)));
#define v12 (*(int *)(frame_ + 4))
#define v13 (*(int *)(frame_ + 8))
#define v14 (*(int *)(frame_ + 12))
  int v4; // edx
  int v5; // esi
  int v6; // edi
  int v7; // ebx
  int v8; // eax
  char v9; // cl
  int v10; // esi



  int v15; // [esp+28h] [ebp+4h]
  int v16; // [esp+2Ch] [ebp+8h]

  v4 = a1 << 15;
  v5 = a1 << 22;
  v6 = (a1 << 29) | (a2 >> 3);
  v7 = a2 << 11;
  v12 = dword_100358C8;
  v8 = (16 * a1) >> (21 - dword_10035C40);
  v15 = dword_100358CC;
  v9 = 21 - dword_10035C40 + 4;
  v14 = dword_100358CC | dword_100358C8 & v8;
  a3[7] = v14;
  v16 = ((v14 + a4) >> 1) + (v15 | v12 & ((int)(16 * a2) >> v9));
  a3[3] = v16;
  v13 = ((v16 + a4) >> 1) + (v15 | v12 & (v7 << 7 >> v9));
  a3[1] = v13;
  v10 = ((v14 + v16) >> 1) + (v15 | v12 & (v5 >> v9));
  a3[5] = v10;
  *a3 = ((v13 + a4) >> 1) + (v15 | (v7 << 14 >> v9));
  a3[2] = ((v16 + v13) >> 1) + (v15 | v12 & (v7 >> v9));
  a3[4] = ((v10 + v16) >> 1) + (v15 | v12 & (v6 >> v9));
  a3[6] = ((v14 + v10) >> 1) + (v15 | v12 & (v4 >> v9));
  return v14;
}
#undef v12
#undef v13
#undef v14


// ---- 1000c040 sub_1000C040
int __cdecl sub_1000C040(int a1)
{
  return (int)(__int64)((double (*)())(uintptr_t)(unsigned)dword_100232C4)(a1);   /* __usercall: call the double function, __ftol, eax */
}

// ---- 1000a390 sub_1000A390
double __cdecl sub_1000A390(int a1)
{
  __int16 v = 0;
  if ( a1 >= 0 && a1 < dword_10029700 )
    v = *(__int16 *)(dword_10035768 + 4 * a1 + 2);
  return v;
}
