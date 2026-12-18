CXX      := x86_64-w64-mingw32-g++
WINDRES  := x86_64-w64-mingw32-windres
CXXFLAGS := -mwindows -std=c++17 -O2 -Wall -Wextra -Werror -s -static -static-libgcc -static-libstdc++
LIBS     := -ldinput8 -ldxguid -lole32 -lhid -lsetupapi -lcomctl32 -lgdi32 -luser32 -lshell32 -lcomdlg32 -ladvapi32 -lwinhttp
TARGET   := TM-FFB-Zero.exe
RES_OBJ  := resource.o

.PHONY: all clean installer

all: $(TARGET)

$(RES_OBJ): src/resource.rc src/app.manifest assets/icon.ico
	$(WINDRES) -I src src/resource.rc -O coff -o $(RES_OBJ)

$(TARGET): src/main.cpp src/game_scanner.h src/updater.h $(RES_OBJ)
	$(CXX) $(CXXFLAGS) -o $(TARGET) src/main.cpp $(RES_OBJ) $(LIBS)

clean:
	rm -f $(TARGET) $(RES_OBJ)

VERSION := 2.2.2

installer: $(TARGET)
	makensis -DAPP_VERSION=$(VERSION) installer/tm-ffb-zero.nsi
