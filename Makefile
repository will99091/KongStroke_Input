# KongStroke_Standalone — Native Windows 10/11 TSF IME Makefile
# Builds cleanly on Linux (Ubuntu/Debian) with mingw-w64 + mono-mcs

VERSION ?= 1.1.1
CXX_HOST := g++
CXX64    := x86_64-w64-mingw32-g++
CXX32    := i686-w64-mingw32-g++
WR64     := x86_64-w64-mingw32-windres
WR32     := i686-w64-mingw32-windres
STRIP64  := x86_64-w64-mingw32-strip
STRIP32  := i686-w64-mingw32-strip
MCS      := mcs

SRCS     := src/dllmain.cpp src/tsf_ime.cpp src/engine.cpp src/candidate_ui.cpp src/langbar.cpp
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -DUNICODE -D_UNICODE -shared -static -static-libgcc -static-libstdc++ -Wl,--enable-stdcall-fixup
LIBS     := -lole32 -loleaut32 -luuid -luser32 -lgdi32 -ladvapi32 -lshell32 -lmsimg32 -ldwmapi

.PHONY: all test build package clean

all: test build package

test:
	@mkdir -p build
	$(CXX_HOST) -std=c++17 -O2 -Wall -Wextra -o build/ks_test src/test_engine.cpp src/engine.cpp
	./build/ks_test assets/kongstroke.dat

build:
	@mkdir -p build dist
	$(WR64) -I src src/resource.rc -O coff -o build/resource_x64.o
	$(WR32) -I src src/resource.rc -O coff -o build/resource_x86.o
	$(WR64) -I ui ui/KongStroke_Settings.rc -O res -o build/settings.res
	$(CXX64) $(CXXFLAGS) $(SRCS) build/resource_x64.o src/exports.def -o dist/KongStrokeIME64.dll $(LIBS)
	$(CXX32) $(CXXFLAGS) $(SRCS) build/resource_x86.o src/exports.def -o dist/KongStrokeIME32.dll $(LIBS)
	$(STRIP64) -s dist/KongStrokeIME64.dll
	$(STRIP32) -s dist/KongStrokeIME32.dll
	$(MCS) -target:winexe -optimize+ -win32res:build/settings.res -r:System.Windows.Forms.dll -r:System.Drawing.dll -out:dist/KongStroke_Settings.exe ui/KongStroke_Settings.cs
	cp assets/kongstroke.dat dist/kongstroke.dat
	cp src/icons/*.ico dist/
	cp installer/install.bat installer/uninstall.bat dist/
	@echo "=== Build complete ==="
	@ls -lh dist/KongStrokeIME64.dll dist/KongStrokeIME32.dll dist/KongStroke_Settings.exe dist/kongstroke.dat

package: build
	@python3 -c 'import os, zipfile; dist="dist"; out="dist/KongStroke_Standalone_v$(VERSION).zip"; files=["install.bat","uninstall.bat","KongStrokeIME64.dll","KongStrokeIME32.dll","KongStroke_Settings.exe","kongstroke.dat","kongstroke.ico","mode_mix_dark.ico","mode_mix_light.ico","mode_zh_dark.ico","mode_zh_light.ico","mode_en_dark.ico","mode_en_light.ico"]; zf=zipfile.ZipFile(out,"w",zipfile.ZIP_DEFLATED,compresslevel=9); [zf.write(os.path.join(dist,f),f) for f in files]; zf.close(); print("Packaged:",out,f"{os.path.getsize(out)/1024/1024:.2f} MB")'
	makensis -V2 -DVERSION=$(VERSION) -DDISTDIR=../dist -DOUTFILE=../dist/KongStroke_Input_Setup_v$(VERSION).exe installer/KongStroke_Setup.nsi
	@ls -lh dist/KongStroke_Input_Setup_v$(VERSION).exe
	@cd dist && sha256sum KongStroke_Input_Setup_v$(VERSION).exe KongStroke_Standalone_v$(VERSION).zip KongStrokeIME64.dll KongStrokeIME32.dll KongStroke_Settings.exe > SHA256SUMS.txt
	@cat dist/SHA256SUMS.txt

clean:
	rm -rf build dist
