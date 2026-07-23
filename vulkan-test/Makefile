CXX = g++
DEBUGFLAGS = -g -O0
RELEASEFLAGS = -O2 -DNDEBUG
LDFLAGS = -lglfw -lvulkan -ldl -lpthread -lX11 -lXxf86vm -lXrandr -lXi
STB_INCLUDE_PATH = /home/noriaki/libraries/stb
TINYOBJ_INCLUDE_PATH = /home/noriaki/libraries/tinyobjloader

TARGET = VulkanTest
SRCS = $(shell find src -name '*.cpp')
OBJS = $(SRCS:.cpp=.o)
DEPS = $(shell find src \( -name '*.h' -o -name '*.hpp' \))

CXXFLAGS = -std=c++17 -Wall -Wextra -Isrc -I$(STB_INCLUDE_PATH) -I$(TINYOBJ_INCLUDE_PATH)

# Default: debug build (validation layers enabled, NDEBUG undefined)
CXXFLAGS += $(DEBUGFLAGS)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $(TARGET) $(OBJS) $(LDFLAGS)

src/%.o: src/%.cpp $(DEPS)
	$(CXX) $(CXXFLAGS) -c -o $@ $<

.PHONY: debug release test clean

debug: $(TARGET)

release: CXXFLAGS := -std=c++17 -Wall -Wextra -Isrc -I$(STB_INCLUDE_PATH) -I$(TINYOBJ_INCLUDE_PATH) $(RELEASEFLAGS)
release: clean $(TARGET)

test: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET) $(OBJS)
