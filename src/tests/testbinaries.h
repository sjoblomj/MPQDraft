// testbinaries.h : The SEMPQ stub and the patcher DLL for the tests that make
// SEMPQs, from beside the tests, where MPQDraftTestFiles puts them

#ifndef TESTBINARIES_H
#define TESTBINARIES_H

#include <QCoreApplication>
#include <QDir>
#include "sempq/SEMPQCreator.h"

inline std::string besideTestsPath(const char* name)
{
	return QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/" + name).toLocal8Bit().toStdString();
}

inline SEMPQBinaries testSEMPQBinaries()
{
	return sempqBinariesFromFiles(besideTestsPath("MPQStub.exe"), besideTestsPath("MPQDraftDLL.dll"));
}

#endif // TESTBINARIES_H
