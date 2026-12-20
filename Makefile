# With no arguments, only build ordinary Linux user-space programs.
.PHONY: all check qemu trace report clean
all:
	$(MAKE) -C linux-thread-scheduling-demo
	$(MAKE) -C kfetch-kernel-module client

check:
	$(MAKE) -C linux-thread-scheduling-demo test
	$(MAKE) -C kfetch-kernel-module test
	$(MAKE) -C riscv-kernel-syscalls test
	python3 -m unittest discover -s tests -v
	bash -n tools/qemu.sh

qemu:
	bash tools/qemu.sh

trace:
	$(MAKE) -C linux-thread-scheduling-demo
	mkdir -p build
	linux-thread-scheduling-demo/sched_demo -n 3 -t 0.025 -s NORMAL,NORMAL,NORMAL -p -1,-1,-1 --trace build/native.csv
	python3 tools/trace.py build/native.csv -o build/native.svg --html build/native.html

report:
	mkdir -p build/example
	python3 tools/trace.py --guest-log docs/guest.txt -o build/example/scheduler.svg --html build/example/scheduler.html

clean:
	$(MAKE) -C linux-thread-scheduling-demo clean
	$(MAKE) -C kfetch-kernel-module clean
	$(MAKE) -C riscv-kernel-syscalls clean
	$(RM) build/native.csv build/native.svg build/native.html
