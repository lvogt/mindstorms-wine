/* Generated stub fantom.dll: every call fails with "no NXT found". */
#include <stdint.h>
#define STUB_STATUS (-142005)  /* negative = error in Fantom */

#include <windows.h>
BOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID p){ (void)h;(void)r;(void)p; return TRUE; }

__declspec(dllexport) uintptr_t __cdecl nFANTOM100_createNXT(uintptr_t a0, uintptr_t a1, uintptr_t a2) {
  (void)a0; (void)a1; 
  if (a2) *(int32_t*)a2 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_createNXTIterator(uintptr_t a0, uintptr_t a1, uintptr_t a2) {
  (void)a0; (void)a1; 
  if (a2) *(int32_t*)a2 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_createNXTIteratorWithSearchFlags(uintptr_t a0, uintptr_t a1, uintptr_t a2, uintptr_t a3) {
  (void)a0; (void)a1; (void)a2; 
  if (a3) *(int32_t*)a3 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_createNXTListener(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_destroyNXT(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_destroyNXTIterator(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_destroyNXTListener(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iFileIterator_advance(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iFileIterator_getFile(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iFileIterator_getName(uintptr_t a0, uintptr_t a1, uintptr_t a2) {
  (void)a0; (void)a1; 
  if (a2) *(int32_t*)a2 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iFileIterator_getSize(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iFile_close(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iFile_getAvailableSize(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iFile_getName(uintptr_t a0, uintptr_t a1, uintptr_t a2) {
  (void)a0; (void)a1; 
  if (a2) *(int32_t*)a2 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iFile_getSize(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iFile_openForDataAppend(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iFile_openForDataWrite(uintptr_t a0, uintptr_t a1, uintptr_t a2) {
  (void)a0; (void)a1; 
  if (a2) *(int32_t*)a2 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iFile_openForLinearWrite(uintptr_t a0, uintptr_t a1, uintptr_t a2) {
  (void)a0; (void)a1; 
  if (a2) *(int32_t*)a2 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iFile_openForRead(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iFile_openForWrite(uintptr_t a0, uintptr_t a1, uintptr_t a2) {
  (void)a0; (void)a1; 
  if (a2) *(int32_t*)a2 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iFile_read(uintptr_t a0, uintptr_t a1, uintptr_t a2, uintptr_t a3) {
  (void)a0; (void)a1; (void)a2; 
  if (a3) *(int32_t*)a3 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iFile_remove(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iFile_write(uintptr_t a0, uintptr_t a1, uintptr_t a2, uintptr_t a3) {
  (void)a0; (void)a1; (void)a2; 
  if (a3) *(int32_t*)a3 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iModuleIterator_advance(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iModuleIterator_getModule(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iModuleIterator_getName(uintptr_t a0, uintptr_t a1, uintptr_t a2) {
  (void)a0; (void)a1; 
  if (a2) *(int32_t*)a2 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iModule_getIOMapSize(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iModule_getModuleID(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iModule_getModuleSize(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iModule_getName(uintptr_t a0, uintptr_t a1, uintptr_t a2) {
  (void)a0; (void)a1; 
  if (a2) *(int32_t*)a2 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iModule_readIOMap(uintptr_t a0, uintptr_t a1, uintptr_t a2, uintptr_t a3, uintptr_t a4) {
  (void)a0; (void)a1; (void)a2; (void)a3; 
  if (a4) *(int32_t*)a4 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iModule_writeIOMap(uintptr_t a0, uintptr_t a1, uintptr_t a2, uintptr_t a3, uintptr_t a4) {
  (void)a0; (void)a1; (void)a2; (void)a3; 
  if (a4) *(int32_t*)a4 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXTIterator_advance(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXTIterator_getNXT(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXTIterator_getName(uintptr_t a0, uintptr_t a1, uintptr_t a2) {
  (void)a0; (void)a1; 
  if (a2) *(int32_t*)a2 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXTIterator_scan(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_bluetoothFactoryReset(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_bootIntoFirmwareDownloadMode(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_createFile(uintptr_t a0, uintptr_t a1, uintptr_t a2) {
  (void)a0; (void)a1; 
  if (a2) *(int32_t*)a2 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_createFileIterator(uintptr_t a0, uintptr_t a1, uintptr_t a2) {
  (void)a0; (void)a1; 
  if (a2) *(int32_t*)a2 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_createModule(uintptr_t a0, uintptr_t a1, uintptr_t a2, uintptr_t a3, uintptr_t a4, uintptr_t a5) {
  (void)a0; (void)a1; (void)a2; (void)a3; (void)a4; 
  if (a5) *(int32_t*)a5 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_createModuleIterator(uintptr_t a0, uintptr_t a1, uintptr_t a2) {
  (void)a0; (void)a1; 
  if (a2) *(int32_t*)a2 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_destroyFile(uintptr_t a0, uintptr_t a1, uintptr_t a2) {
  (void)a0; (void)a1; 
  if (a2) *(int32_t*)a2 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_destroyFileIterator(uintptr_t a0, uintptr_t a1, uintptr_t a2) {
  (void)a0; (void)a1; 
  if (a2) *(int32_t*)a2 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_destroyModule(uintptr_t a0, uintptr_t a1, uintptr_t a2) {
  (void)a0; (void)a1; 
  if (a2) *(int32_t*)a2 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_destroyModuleIterator(uintptr_t a0, uintptr_t a1, uintptr_t a2) {
  (void)a0; (void)a1; 
  if (a2) *(int32_t*)a2 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_downloadFirmware(uintptr_t a0, uintptr_t a1, uintptr_t a2, uintptr_t a3) {
  (void)a0; (void)a1; (void)a2; 
  if (a3) *(int32_t*)a3 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_eraseUserFlash(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_findDeviceInFirmwareDownloadMode(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_getDeviceInfo(uintptr_t a0, uintptr_t a1, uintptr_t a2, uintptr_t a3, uintptr_t a4, uintptr_t a5) {
  (void)a0; (void)a1; (void)a2; (void)a3; (void)a4; 
  if (a5) *(int32_t*)a5 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_getFirmwareVersion(uintptr_t a0, uintptr_t a1, uintptr_t a2, uintptr_t a3, uintptr_t a4, uintptr_t a5) {
  (void)a0; (void)a1; (void)a2; (void)a3; (void)a4; 
  if (a5) *(int32_t*)a5 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_getResourceString(uintptr_t a0, uintptr_t a1, uintptr_t a2) {
  (void)a0; (void)a1; 
  if (a2) *(int32_t*)a2 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_pollAvailableLength(uintptr_t a0, uintptr_t a1, uintptr_t a2) {
  (void)a0; (void)a1; 
  if (a2) *(int32_t*)a2 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_read(uintptr_t a0, uintptr_t a1, uintptr_t a2, uintptr_t a3) {
  (void)a0; (void)a1; (void)a2; 
  if (a3) *(int32_t*)a3 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_readBufferData(uintptr_t a0, uintptr_t a1, uintptr_t a2, uintptr_t a3, uintptr_t a4) {
  (void)a0; (void)a1; (void)a2; (void)a3; 
  if (a4) *(int32_t*)a4 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_readImmediate(uintptr_t a0, uintptr_t a1, uintptr_t a2, uintptr_t a3) {
  (void)a0; (void)a1; (void)a2; 
  if (a3) *(int32_t*)a3 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_sendDirectCommand(uintptr_t a0, uintptr_t a1, uintptr_t a2, uintptr_t a3, uintptr_t a4, uintptr_t a5, uintptr_t a6) {
  (void)a0; (void)a1; (void)a2; (void)a3; (void)a4; (void)a5; 
  if (a6) *(int32_t*)a6 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_setName(uintptr_t a0, uintptr_t a1, uintptr_t a2) {
  (void)a0; (void)a1; 
  if (a2) *(int32_t*)a2 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_iNXT_write(uintptr_t a0, uintptr_t a1, uintptr_t a2, uintptr_t a3) {
  (void)a0; (void)a1; (void)a2; 
  if (a3) *(int32_t*)a3 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_isPaired(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_pairBluetooth(uintptr_t a0, uintptr_t a1, uintptr_t a2, uintptr_t a3) {
  (void)a0; (void)a1; (void)a2; 
  if (a3) *(int32_t*)a3 = STUB_STATUS;
  return 0;
}
__declspec(dllexport) uintptr_t __cdecl nFANTOM100_unpairBluetooth(uintptr_t a0, uintptr_t a1) {
  (void)a0; 
  if (a1) *(int32_t*)a1 = STUB_STATUS;
  return 0;
}
