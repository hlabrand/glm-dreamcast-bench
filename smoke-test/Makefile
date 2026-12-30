TARGET = smoke-kos-make.elf
OBJS = main.o

KOS_CPPFLAGS += -std=c++17 -O3 -DNDEBUG -DGLM_FORCE_SH4ZAM -Wall -Wextra -Werror

all: rm-elf $(TARGET)

include $(KOS_BASE)/Makefile.rules

clean: rm-elf
	-rm -f $(OBJS)

rm-elf:
	-rm -f $(TARGET)

$(TARGET): $(OBJS)
	kos-c++ -o $(TARGET) $(OBJS) -lsh4zam
