#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <algorithm>

// Code is based on Skywing's code, with slight tweaks. The license of this file is not precisely known at the moment.

typedef unsigned char STACKBYTES, *LPSTACKBYTES;
typedef unsigned char CODEBYTES, *LPCODEBYTES;

char szExceptionInformation[16 << 10];

void __cdecl DumphexToFile(void *Param, const char *pszFormat, ...)
{

	va_list vlArgs;
	char szTempBuffer[255], szBuffer[255], *p;
	int BufPos;
	DWORD dwBytesWritten;

	va_start(vlArgs, pszFormat);
	wvsprintf(szTempBuffer, pszFormat, vlArgs);
	va_end(vlArgs);

	for(p = szTempBuffer, BufPos = 0; *p; p++) {
		if(*p == '\n')
			szBuffer[BufPos++] = '\r';

		szBuffer[BufPos++] = *p;
	}

	szBuffer[BufPos] = '\0';

	WriteFile((HANDLE)Param, szBuffer, strlen(szBuffer), &dwBytesWritten, 0);

}

int __cdecl wsprintfcat(LPSTR lpszBuffer, LPCSTR lpszFormat, ...)
{
	va_list vlArgs;
	int iResult;

	va_start(vlArgs, lpszFormat);
	iResult = wvsprintf(lpszBuffer + strlen(lpszBuffer), lpszFormat, vlArgs);
	va_end(vlArgs);

	return iResult;
}

HANDLE CreateReportLogFile(void)
{

	HANDLE hReportLog;

	hReportLog = CreateFile("MPQDraft Fatal Exception Log.txt", GENERIC_WRITE, FILE_SHARE_READ, 0, OPEN_ALWAYS,
		FILE_ATTRIBUTE_NORMAL, 0);

	SetFilePointer(hReportLog, 0, 0, FILE_END);


	return hReportLog;
}

bool GetLogicalAddress(LPVOID lpAddress, LPSTR lpszFileName, DWORD dwBufferSize,
					   LPDWORD lpdwSection, LPDWORD lpdwOffset)
{
	MEMORY_BASIC_INFORMATION mbi;
	PIMAGE_DOS_HEADER pDosHdr;
	PIMAGE_NT_HEADERS pNtHdr;
	PIMAGE_SECTION_HEADER pSection;
	DWORD dwRVA, dwSectionStart, dwSectionEnd, dwIdx;

	if(!lpszFileName || !dwBufferSize || !lpdwSection || !lpdwOffset)
		return false;

	if(!VirtualQuery(lpAddress, &mbi, sizeof(mbi)))
		return false;

	if(!GetModuleFileName((HMODULE)mbi.AllocationBase, lpszFileName, dwBufferSize))
		return false;

	pDosHdr = (PIMAGE_DOS_HEADER)mbi.AllocationBase;
	pNtHdr = (PIMAGE_NT_HEADERS)((LPBYTE)mbi.AllocationBase + pDosHdr->e_lfanew);
	pSection = IMAGE_FIRST_SECTION(pNtHdr);
	dwRVA = (DWORD)((LPBYTE)lpAddress - (LPBYTE)mbi.AllocationBase);

	for(dwIdx = 0; dwIdx < pNtHdr->FileHeader.NumberOfSections; dwIdx++, pSection++) {
		dwSectionStart = pSection->VirtualAddress;
		dwSectionEnd = dwSectionStart + (std::max)(pSection->SizeOfRawData, pSection->Misc.VirtualSize);

		if(dwRVA >= dwSectionStart && dwRVA <= dwSectionEnd) {
			*lpdwSection = dwIdx+1;
			*lpdwOffset = dwRVA - dwSectionStart;
			
			return true;
		}
	}

	return false;
}

void AppendStamp(LPSTR lpszBuffer)
{
	SYSTEMTIME st;
	GetLocalTime(&st);

	wsprintfcat(lpszBuffer, "%02u/%02u/%02u %02u:%02u:%02u.%03d",
		st.wMonth, st.wDay, st.wYear,
		st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
//		tm->tm_mon+1, tm->tm_mday, tm->tm_year+1900,
//		tm->tm_hour, tm->tm_min, tm->tm_sec, tm->tm_s);
}

void DumpBytes(HANDLE hReportLog, LPBYTE lpBytes, DWORD dwMaxPosition)
{
	DWORD dwPosition, dwBytesWritten;
	char szBuffer[16];

	for(dwPosition = 0;
		dwPosition < dwMaxPosition && !IsBadReadPtr(&lpBytes[dwPosition], 16);
		dwPosition += 16) {
		wsprintf(szBuffer, "0x%08x: ", &lpBytes[dwPosition]);
		WriteFile(hReportLog, szBuffer, strlen(szBuffer), &dwBytesWritten, 0);
		//CMemDumpHex((const char *)&lpBytes[dwPosition], 16, -1, DumphexToFile, (void *)hReportLog);
	}
}

void DumpStackBytes(HANDLE hReportLog, LPSTACKBYTES lpStack, DWORD dwMaxStackPosition)
{
	DWORD dwBytesWritten;
	static LPCSTR lpszStackBytesStart = "\r\nStack bytes:\r\n";

	WriteFile(hReportLog, lpszStackBytesStart, strlen(lpszStackBytesStart), &dwBytesWritten, 0);
	DumpBytes(hReportLog, (LPBYTE)lpStack, dwMaxStackPosition);
}

void DumpCodeBytes(HANDLE hReportLog, LPCODEBYTES lpCode, DWORD dwMaxCodePosition)
{
	DWORD dwBytesWritten;
	static LPCSTR lpszCodeBytesStart = "\r\nCode bytes:\r\n";

	WriteFile(hReportLog, lpszCodeBytesStart, strlen(lpszCodeBytesStart), &dwBytesWritten, 0);
	DumpBytes(hReportLog, (LPBYTE)lpCode, dwMaxCodePosition);
}

LPCSTR GetExceptionName(DWORD dwExceptionCode)
{
	switch(dwExceptionCode) {

	case EXCEPTION_ACCESS_VIOLATION:
		return "EXCEPTION_ACCESS_VIOLATION";

	case EXCEPTION_DATATYPE_MISALIGNMENT:
		return "EXCEPTION_DATATYPE_MISALIGNMENT";

	case EXCEPTION_BREAKPOINT:
		return "EXCEPTION_BREAKPOINT";

	case EXCEPTION_SINGLE_STEP:
		return "EXCEPTION_SINGLE_STEP";

	case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
		return "EXCEPTION_ARRAY_BOUNDS_EXCEEDED";

	case EXCEPTION_FLT_DENORMAL_OPERAND:
		return "EXCEPTION_FLT_DENORMAL_OPERAND";

	case EXCEPTION_FLT_DIVIDE_BY_ZERO:
		return "EXCEPTION_FLT_DIVIDE_BY_ZERO";

	case EXCEPTION_FLT_INEXACT_RESULT:
		return "EXCEPTION_FLT_INEXACT_RESULT";

	case EXCEPTION_FLT_INVALID_OPERATION:
		return "EXCEPTION_FLT_INVALID_OPERATION";

	case EXCEPTION_FLT_OVERFLOW:
		return "EXCEPTION_FLT_OVERFLOW";

	case EXCEPTION_FLT_STACK_CHECK:
		return "EXCEPTION_FLT_STACK_CHECK";

	case EXCEPTION_FLT_UNDERFLOW:
		return "EXCEPTION_FLT_UNDERFLOW";

	case EXCEPTION_INT_DIVIDE_BY_ZERO:
		return "EXCEPTION_INT_DIVIDE_BY_ZERO";

	case EXCEPTION_INT_OVERFLOW:
		return "EXCEPTION_INT_OVERFLOW";

	case EXCEPTION_PRIV_INSTRUCTION:
		return "EXCEPTION_PRIV_INSTRUCTION";

	case EXCEPTION_IN_PAGE_ERROR:
		return "EXCEPTION_IN_PAGE_ERROR";

	case EXCEPTION_ILLEGAL_INSTRUCTION:
		return "EXCEPTION_ILLEGAL_INSTRUCTION";

	case EXCEPTION_NONCONTINUABLE_EXCEPTION:
		return "EXCEPTION_NONCONTINUABLE_EXCEPTION";

	case EXCEPTION_STACK_OVERFLOW:
		return "EXCEPTION_STACK_OVERFLOW";

	case EXCEPTION_INVALID_DISPOSITION:
		return "EXCEPTION_INVALID_DISPOSITION";

	case EXCEPTION_GUARD_PAGE:
		return "EXCEPTION_GUARD_PAGE";

	case EXCEPTION_INVALID_HANDLE:
		return "EXCEPTION_INVALID_HANDLE";

	default:
		return "<unknown>";
	}
}

int HandleException(DWORD dwExceptionCode, LPEXCEPTION_POINTERS lpExceptionPointers,
					LPVOID lpCallerAddress, bool bFatal)
{
/*	static critical_section ctExcept;
	autolock lock(ctExcept);*/


	char szModule[MAX_PATH];
	DWORD dwSection, dwOffset, dwContext, dwBytesWritten;
	LPDWORD lpdwFrame, lpdwPrevFrame;
	HANDLE hReportLog;

	GetLogicalAddress(lpExceptionPointers->ExceptionRecord->ExceptionAddress, szModule,
		sizeof(szModule), &dwSection, &dwOffset);

	wsprintf(szExceptionInformation,
		"------------------------------------------------------\r\n\r\nMPQDraft fatal exception"
		" report:\r\n");

	/*wsprintfcat(szExceptionInformation, "Version: %d.%02d\r\nTime: ", version >> 8,
		version & 0xff);*/

	AppendStamp(szExceptionInformation);

	strcat(szExceptionInformation, "\r\n\r\n");

	wsprintfcat(szExceptionInformation,	"Exception code:  %08x %s\r\nFault address:   %08x"
		" %02x:%08x %s\r\n", dwExceptionCode, GetExceptionName(dwExceptionCode),
		lpExceptionPointers->ExceptionRecord->ExceptionAddress, dwSection, dwOffset, szModule);

	GetLogicalAddress(lpCallerAddress, szModule, sizeof(szModule), &dwSection, &dwOffset);

	wsprintfcat(szExceptionInformation, "Handler address: %08x %02x:%08x %s\r\n\r\n",
		lpCallerAddress, dwSection, dwOffset, szModule);

	wsprintfcat(szExceptionInformation,
		"Registers:\r\nEAX:%08x\r\nEBX:%08x\r\nECX:%08x\r\nEDX:%08x\r\nESI:%08x\r\nEDI:%08x\r\n",
		lpExceptionPointers->ContextRecord->Eax, lpExceptionPointers->ContextRecord->Ebx,
		lpExceptionPointers->ContextRecord->Ecx, lpExceptionPointers->ContextRecord->Edx,
		lpExceptionPointers->ContextRecord->Esi, lpExceptionPointers->ContextRecord->Edi);

	wsprintfcat(szExceptionInformation, "CS:EIP:%04x:%08x\r\nSS:ESP:%04x:%08x  EBP:%08x\r\n", 
		lpExceptionPointers->ContextRecord->SegCs, lpExceptionPointers->ContextRecord->Eip,
		lpExceptionPointers->ContextRecord->SegSs, lpExceptionPointers->ContextRecord->Esp,
		lpExceptionPointers->ContextRecord->Ebp);

	wsprintfcat(szExceptionInformation, "DS:%04x ES:%04x FS:%04x GS:%04x\r\nFlags:%08x\r\n",
		lpExceptionPointers->ContextRecord->SegDs, lpExceptionPointers->ContextRecord->SegEs,
		lpExceptionPointers->ContextRecord->SegFs, lpExceptionPointers->ContextRecord->SegGs,
		lpExceptionPointers->ContextRecord->EFlags);

	strcat(szExceptionInformation,
		"\r\nCall stack:\r\nAddress   Frame     Logical addr   Module\r\n");

	dwContext = lpExceptionPointers->ContextRecord->Eip;
	lpdwFrame = (LPDWORD)lpExceptionPointers->ContextRecord->Ebp;

	do { // Stack walk
		GetLogicalAddress((LPVOID)dwContext, szModule, sizeof(szModule), &dwSection, &dwOffset);

		wsprintfcat(szExceptionInformation, "%08x  %08x  %04x:%08x  %s\r\n", dwContext,
			lpdwFrame,
			dwSection, dwOffset, szModule);

		// EBP needn't be a frame at all: code built without frame pointers uses it for other things
		if(((UINT_PTR)lpdwFrame & (sizeof(DWORD) - 1)) || IsBadReadPtr(lpdwFrame, sizeof(DWORD)*2))
			break;

		dwContext = lpdwFrame[1];
		lpdwPrevFrame = lpdwFrame;
		lpdwFrame = (LPDWORD)lpdwFrame[0];

		if((UINT_PTR)lpdwFrame & (sizeof(DWORD) - 1))
			break;						// Require DWORD alignment!

		if(lpdwFrame <= lpdwPrevFrame)
			break;

		if(IsBadReadPtr(lpdwFrame, sizeof(DWORD)*2))
			break;
	} while(strlen(szExceptionInformation) < sizeof(szExceptionInformation) - (MAX_PATH + 35));

	hReportLog = CreateReportLogFile();

	if(hReportLog != INVALID_HANDLE_VALUE) {
		WriteFile(hReportLog, szExceptionInformation, strlen(szExceptionInformation),
			&dwBytesWritten, 0);

		DumpStackBytes(hReportLog, (LPSTACKBYTES)lpExceptionPointers->ContextRecord->Esp, 1024);
		DumpCodeBytes(hReportLog, (LPCODEBYTES)lpExceptionPointers->ContextRecord->Eip, 64);

		WriteFile(hReportLog, "\r\n\r\n\r\n\r\n", 4, &dwBytesWritten, 0);

		CloseHandle(hReportLog);
	}

	if(bFatal == true)
		MessageBox(HWND_DESKTOP, szExceptionInformation,
		"MPQDraft fatal exception report - log saved to disk", MB_ICONERROR);


	return EXCEPTION_EXECUTE_HANDLER;
}
