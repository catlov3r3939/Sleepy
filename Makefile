OBJ_FILES = src/sleepy.o
TARGET = libsleepy.so

$(TARGET): $(OBJ_FILES)
	g++ -shared $(OBJ_FILES) -lcurl -o $(TARGET)

src/%.o: src/%.cpp
	g++ -Wall -fPIC -O -g -c $< -o $@

clean:
	rm -f $(OBJ_FILES) $(TARGET)
