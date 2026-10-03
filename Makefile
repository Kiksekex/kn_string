

make:
	gcc -march=native -std=gnu11 -g -O0 -Wall -Wextra -fsanitize=address,undefined test_kn_string.c -o test_kn_string -lcriterion
