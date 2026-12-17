# Sample 38: External preconditioner callback (standalone by default; optional LinglongAMG).
MATRIX_FILE := generated
CONFIG_FILE := config.json

ifdef LINGLONGAMG_ROOT
CPPFLAGS += -DUSE_LINGLONGAMG -I"$(LINGLONGAMG_ROOT)/include"
LDFLAGS += -L"$(LINGLONGAMG_ROOT)/lib" -Wl,-rpath,"$(LINGLONGAMG_ROOT)/lib"
LDLIBS += -llinglongamg
endif

include ../common.mk
