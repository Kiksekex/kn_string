// Criterion tests for kn_string.h
//
// Build (single TU: the header defines KN_STRING_IMPLEMENTATION unconditionally):
//   gcc -std=gnu11 -g -O0 -Wall -Wextra -msse4.2 -mavx512f -mavx512bw -mavx512vl -fsanitize=address,undefined test_kn_string.c -o test_kn_string -lcriterion
//   ./test_kn_string
//
// Tests assert the behaviour described by the header's comments / the obvious
// contract of each function. Tests that hit an infinite loop are caught by
// .timeout; crashes are reported by Criterion as failures.

#include <criterion/criterion.h>
#include <criterion/internal/assert.h>
#include <criterion/logging.h>
#include <criterion/redirect.h>

#include <stdalign.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KN_STRING_IMPLEMENTATION
#include "kn_string.h"

// ---------------------------------------------------------------------------
// helpers
// ---------------------------------------------------------------------------

// The SIMD routines always load 16 bytes, so every buffer gets slack.
#define PAD 32

static string_t make_string(char *buf, size_t buf_size, size_t capacity, const char *init)
{
	memset(buf, 0, buf_size);
	size_t len = strlen(init);
	memcpy(buf, init, len);
	string_t s = {.len = len, .capacity = capacity, .data = buf};
	return s;
}

// string_t backed by a caller-owned, zeroed, padded buffer (independent of the
// allocator functions, so SIMD tests don't depend on kn_string_malloc()).
#define DECL_STRING(name, cap, init) \
	char name##_buf[(cap) + PAD]; \
	string_t name = make_string(name##_buf, sizeof(name##_buf), (cap), (init))

// str_t over a 64-byte zero-padded copy of a literal (safe for 16B over-reads).
#define DECL_STR(name, lit) \
	char name##_buf[64] = lit; \
	str_t name = {.len = sizeof(lit) - 1, .offset_ptr = name##_buf}

#define assert_str_is(s, lit) do { \
	cr_assert_eq((s).len, sizeof(lit) - 1, "len: got %zu, want %zu", \
		(size_t)(s).len, sizeof(lit) - 1); \
	cr_assert(memcmp((s).offset_ptr, (lit), sizeof(lit) - 1) == 0, \
		"content mismatch, want \"%s\"", (lit)); \
} while (0)

#define assert_string_is(p, lit) do { \
	cr_assert_eq((p)->len, sizeof(lit) - 1, "len: got %zu, want %zu", \
		(size_t)(p)->len, sizeof(lit) - 1); \
	cr_assert(memcmp((p)->data, (lit), sizeof(lit) - 1) == 0, \
		"content mismatch, want \"%s\"", (lit)); \
} while (0)

// Intent-agnostic layout check: the data region must lie inside the allocation.
static int data_inside_allocation(const string_t *s, size_t capacity)
{
	uintptr_t base = (uintptr_t)s;
	uintptr_t lo = (uintptr_t)s->data;
	return (lo >= base) && (lo + capacity <= base + sizeof(string_t) + capacity);
}

// buffer of `len` bytes of `fill`, zero slack after
static string_t make_filled(char *buf, size_t buf_size, size_t len, char fill)
{
	memset(buf, 0, buf_size);
	memset(buf, fill, len);
	string_t s = {.len = len, .capacity = buf_size - PAD, .data = buf};
	return s;
}

// ---------------------------------------------------------------------------
// kn_string_malloc
// ---------------------------------------------------------------------------

Test(string_malloc, zero_capacity_returns_null)
{
	cr_assert_null(kn_string_malloc(0));
}

Test(string_malloc, sets_len_and_capacity)
{
	string_t *s = kn_string_malloc(32);
	cr_assert_not_null(s);
	cr_assert_eq(s->len, 0);
	cr_assert_eq(s->capacity, 32);
	free(s);
}

Test(string_malloc, data_points_inside_allocation)
{
	string_t *s = kn_string_malloc(32);
	cr_assert_not_null(s);
	cr_assert(data_inside_allocation(s, 32),
		"data is %td bytes from the struct start, allocation is %zu bytes",
		(char *)s->data - (char *)s, sizeof(string_t) + 32);
	free(s);
}

// ---------------------------------------------------------------------------
// kn_string_malloc_cstring
// ---------------------------------------------------------------------------

Test(string_malloc_cstring, null_cstring_returns_null)
{
	cr_assert_null(kn_string_malloc_cstring(16, NULL));
}

Test(string_malloc_cstring, zero_capacity_returns_null)
{
	cr_assert_null(kn_string_malloc_cstring(0, "abc"));
}

Test(string_malloc_cstring, cstring_longer_than_capacity_returns_null)
{
	cr_assert_null(kn_string_malloc_cstring(2, "abc"));
}

Test(string_malloc_cstring, copies_content)
{
	string_t *s = kn_string_malloc_cstring(16, "hello");
	cr_assert_not_null(s);
	cr_assert_eq(s->capacity, 16);
	cr_assert(data_inside_allocation(s, 16), "data pointer outside allocation");
	assert_string_is(s, "hello");
	free(s);
}

Test(string_malloc_cstring, exact_fit_is_accepted)
{
	string_t *s = kn_string_malloc_cstring(5, "hello");
	cr_assert_not_null(s);
	cr_assert(data_inside_allocation(s, 5), "data pointer outside allocation");
	assert_string_is(s, "hello");
	free(s);
}

Test(string_malloc_cstring, empty_cstring_gives_len_zero)
{
	string_t *s = kn_string_malloc_cstring(8, "");
	cr_assert_not_null(s);
	cr_assert_eq(s->len, 0);
	free(s);
}

// ---------------------------------------------------------------------------
// kn_create_cstring / kn_create_str (caller-provided buffer)
// ---------------------------------------------------------------------------

Test(create_cstring, invalid_arguments_return_null)
{
	alignas(16) char raw[sizeof(string_t) + 64];
	cr_assert_null(kn_create_cstring(NULL, 16, "abc"));
	cr_assert_null(kn_create_cstring(raw, 16, NULL));
	cr_assert_null(kn_create_cstring(raw, 0, "abc"));
}

Test(create_cstring, cstring_longer_than_capacity_returns_null)
{
	alignas(16) char raw[sizeof(string_t) + 64];
	cr_assert_null(kn_create_cstring(raw, 2, "abc"));
}

Test(create_cstring, builds_string_in_place)
{
	alignas(16) char raw[sizeof(string_t) + 64];
	string_t *s = kn_create_cstring(raw, 16, "hello");
	cr_assert_eq((void *)s, (void *)raw);
	cr_assert_eq(s->capacity, 16);
	cr_assert((uintptr_t)s->data + 16 <= (uintptr_t)raw + sizeof(raw),
		"data region escapes the caller's buffer");
	assert_string_is(s, "hello");
}

Test(create_str, invalid_arguments_return_null)
{
	alignas(16) char raw[sizeof(string_t) + 64];
	DECL_STR(sl, "abc");
	cr_assert_null(kn_create_str(NULL, 16, sl));
	cr_assert_null(kn_create_str(raw, 0, sl));
}

Test(create_str, builds_string_in_place)
{
	alignas(16) char raw[sizeof(string_t) + 64];
	DECL_STR(sl, "hello");
	string_t *s = kn_create_str(raw, 16, sl);
	cr_assert_not_null(s);
	cr_assert_eq(s->capacity, 16);
	cr_assert((uintptr_t)s->data + 16 <= (uintptr_t)raw + sizeof(raw),
		"data region escapes the caller's buffer");
	assert_string_is(s, "hello");
}

Test(create_str, slice_longer_than_capacity_returns_null)
{
	alignas(16) char raw[sizeof(string_t) + 64];
	DECL_STR(sl, "hello world");
	cr_assert_null(kn_create_str(raw, 4, sl));
}

// ---------------------------------------------------------------------------
// kn_substring
// ---------------------------------------------------------------------------

Test(substring, in_range)
{
	DECL_STRING(s, 32, "hello world");
	str_t sub = kn_substring(&s, 6, 5);
	cr_assert_eq(sub.offset_ptr, s.data + 6);
	assert_str_is(sub, "world");
}

Test(substring, from_start)
{
	DECL_STRING(s, 32, "hello world");
	str_t sub = kn_substring(&s, 0, 5);
	cr_assert_eq(sub.offset_ptr, s.data);
	assert_str_is(sub, "hello");
}

// the result it returns is 0 as len=100 is larger than the first string
Test(substring, length_clamped_to_remaining_bytes)
{
	DECL_STRING(s, 32, "hello world");
	str_t sub = kn_substring(&s, 6, 100);
	cr_assert_eq(sub.len, 0);
	cr_assert_null(sub.offset_ptr);
}

Test(substring, start_beyond_end_gives_empty)
{
	DECL_STRING(s, 32, "hello");
	str_t sub = kn_substring(&s, 50, 3);
	cr_assert_eq(sub.len, 0);
	cr_assert_null(sub.offset_ptr);
}

// ---------------------------------------------------------------------------
// kn_tostr / kn_tostr_cstring
// ---------------------------------------------------------------------------

Test(tostr, from_cstring)
{
	char text[] = "hello";
	str_t sl = kn_tostr_cstring(text);
	cr_assert_eq(sl.offset_ptr, text);
	assert_str_is(sl, "hello");
}

Test(tostr, from_empty_cstring)
{
	char text[] = "";
	str_t sl = kn_tostr_cstring(text);
	cr_assert_eq(sl.len, 0);
}

Test(tostr, from_string)
{
	DECL_STRING(s, 16, "hello");
	str_t sl = kn_tostr(&s);
	cr_assert_eq(sl.offset_ptr, s.data);
	assert_str_is(sl, "hello");
}

Test(tostr, null_string_gives_empty_slice)
{
	str_t sl = kn_tostr(NULL);
	cr_assert_eq(sl.len, 0);
	cr_assert_null(sl.offset_ptr);
}

// ---------------------------------------------------------------------------
// kn_append_str / kn_append_cstring
// ---------------------------------------------------------------------------

Test(append_str, appends_and_updates_len)
{
	DECL_STRING(s, 16, "foo");
	DECL_STR(sl, "bar");
	cr_assert_eq(kn_append_str(&s, sl), 0);
	assert_string_is(&s, "foobar");
}

Test(append_str, fills_to_exact_capacity)
{
	DECL_STRING(s, 6, "foo");
	DECL_STR(sl, "bar");
	cr_assert_eq(kn_append_str(&s, sl), 0);
	cr_assert_eq(s.len, 6);
}

Test(append_str, overflow_fails_and_leaves_string_untouched)
{
	DECL_STRING(s, 5, "foo");
	DECL_STR(sl, "bar");
	cr_assert_eq(kn_append_str(&s, sl), 1);
	assert_string_is(&s, "foo");
}

Test(append_str, empty_slice_is_a_noop)
{
	DECL_STRING(s, 8, "foo");
	DECL_STR(sl, "");
	cr_assert_eq(kn_append_str(&s, sl), 0);
	assert_string_is(&s, "foo");
}

Test(append_str, slice_of_itself_overlap_is_safe)
{
	DECL_STRING(s, 16, "abc");
	str_t self = kn_tostr(&s);
	cr_assert_eq(kn_append_str(&s, self), 0);
	assert_string_is(&s, "abcabc");
}

Test(append_cstring, appends_and_updates_len)
{
	DECL_STRING(s, 16, "foo");
	cr_assert_eq(kn_append_cstring(&s, "bar"), 0);
	assert_string_is(&s, "foobar");
}

Test(append_cstring, overflow_fails_and_leaves_string_untouched)
{
	DECL_STRING(s, 5, "foo");
	cr_assert_eq(kn_append_cstring(&s, "bar"), 1);
	assert_string_is(&s, "foo");
}

Test(append_cstring, null_dest_fails)
{
	cr_assert_eq(kn_append_cstring(NULL, "bar"), 1);
}

Test(append_cstring, null_cstring_fails)
{
	DECL_STRING(s, 16, "foo");
	cr_assert_eq(kn_append_cstring(&s, NULL), 1);
	assert_string_is(&s, "foo");
}

// ---------------------------------------------------------------------------
// kn_concat
// ---------------------------------------------------------------------------

Test(concat, all_elements_fit)
{
	DECL_STRING(s, 32, "");
	DECL_STR(a, "foo");
	DECL_STR(b, "-");
	DECL_STR(c, "bar");
	str_t parts[3] = {a, b, c};
	cr_assert_eq(kn_concat(&s, parts, 3), 3);
	assert_string_is(&s, "foo-bar");
}

Test(concat, stops_at_first_element_that_does_not_fit)
{
	DECL_STRING(s, 5, "");
	DECL_STR(a, "foo");
	DECL_STR(b, "bar");
	DECL_STR(c, "x");
	str_t parts[3] = {a, b, c};
	cr_assert_eq(kn_concat(&s, parts, 3), 1);
	assert_string_is(&s, "foo");
}

Test(concat, appends_after_existing_content)
{
	DECL_STRING(s, 16, "ab");
	DECL_STR(a, "cd");
	str_t parts[1] = {a};
	cr_assert_eq(kn_concat(&s, parts, 1), 1);
	assert_string_is(&s, "abcd");
}

Test(concat, null_arguments_return_zero)
{
	DECL_STRING(s, 16, "");
	DECL_STR(a, "x");
	str_t parts[1] = {a};
	cr_assert_eq(kn_concat(NULL, parts, 1), 0);
	cr_assert_eq(kn_concat(&s, NULL, 1), 0);
}

Test(concat, zero_elements_returns_zero)
{
	DECL_STRING(s, 16, "ab");
	DECL_STR(a, "x");
	str_t parts[1] = {a};
	cr_assert_eq(kn_concat(&s, parts, 0), 0);
	assert_string_is(&s, "ab");
}

// ---------------------------------------------------------------------------
// kn_contains_str
// ---------------------------------------------------------------------------

Test(contains_str, match_at_start)
{
	DECL_STRING(s, 32, "hello world");
	DECL_STR(n, "hello");
	cr_assert_eq(kn_contains_str(&s, n), 1);
}

Test(contains_str, match_in_middle)
{
	DECL_STRING(s, 32, "hello world");
	DECL_STR(n, "o w");
	cr_assert_eq(kn_contains_str(&s, n), 1);
}

Test(contains_str, match_at_very_end)
{
	DECL_STRING(s, 32, "hello");
	DECL_STR(n, "llo");
	cr_assert_eq(kn_contains_str(&s, n), 1);
}

Test(contains_str, slice_equals_whole_string)
{
	DECL_STRING(s, 32, "hello");
	DECL_STR(n, "hello");
	cr_assert_eq(kn_contains_str(&s, n), 1);
}

Test(contains_str, single_char_at_last_position)
{
	DECL_STRING(s, 32, "hello");
	DECL_STR(n, "o");
	cr_assert_eq(kn_contains_str(&s, n), 1);
}

Test(contains_str, partial_first_char_matches_before_real_match)
{
	DECL_STRING(s, 32, "aaab");
	DECL_STR(n, "aab");
	cr_assert_eq(kn_contains_str(&s, n), 1);
}

Test(contains_str, absent)
{
	DECL_STRING(s, 32, "hello world");
	DECL_STR(n, "xyz");
	cr_assert_eq(kn_contains_str(&s, n), 0);
}

Test(contains_str, slice_longer_than_string)
{
	DECL_STRING(s, 32, "hi");
	DECL_STR(n, "hello");
	cr_assert_eq(kn_contains_str(&s, n), 0);
}

Test(contains_str, empty_or_null_inputs_return_zero)
{
	DECL_STRING(s, 32, "hello");
	DECL_STRING(empty, 32, "");
	DECL_STR(n, "he");
	DECL_STR(e, "");
	str_t null_slice = {.len = 2, .offset_ptr = NULL};
	cr_assert_eq(kn_contains_str(&s, e), 0);
	cr_assert_eq(kn_contains_str(&s, null_slice), 0);
	cr_assert_eq(kn_contains_str(&empty, n), 0);
}

// ---------------------------------------------------------------------------
// kn_puts_str
// ---------------------------------------------------------------------------

static void redirect_stdout(void)
{
	cr_redirect_stdout();
}

Test(puts_str, prints_slice_not_the_rest_of_the_buffer, .init = redirect_stdout)
{
	DECL_STR(sl, "hello world");
	sl.len = 5;
	kn_puts_str(sl);
	fflush(stdout);
	cr_assert_stdout_eq_str("hello\n");
}

Test(puts_str, empty_slice_prints_just_a_newline, .init = redirect_stdout)
{
	DECL_STR(sl, "");
	kn_puts_str(sl);
	fflush(stdout);
	cr_assert_stdout_eq_str("\n");
}

// ---------------------------------------------------------------------------
// SIMD: kn_str_eq_simd
// ---------------------------------------------------------------------------

Test(str_eq_simd, equal_short_strings, .timeout = 2)
{
	DECL_STR(a, "hello");
	DECL_STR(b, "hello");
	cr_assert_eq(kn_str_eq_simd(a, b), 1);
}

Test(str_eq_simd, different_same_length, .timeout = 2)
{
	DECL_STR(a, "hello");
	DECL_STR(b, "hellp");
	cr_assert_eq(kn_str_eq_simd(a, b), 0);
}

Test(str_eq_simd, different_lengths, .timeout = 2)
{
	DECL_STR(a, "hello");
	DECL_STR(b, "hello!");
	cr_assert_eq(kn_str_eq_simd(a, b), 0);
}

Test(str_eq_simd, null_or_empty_returns_zero, .timeout = 2)
{
	DECL_STR(a, "hello");
	DECL_STR(e, "");
	str_t null_slice = {.len = 5, .offset_ptr = NULL};
	cr_assert_eq(kn_str_eq_simd(a, e), 0);
	cr_assert_eq(kn_str_eq_simd(a, null_slice), 0);
	cr_assert_eq(kn_str_eq_simd(null_slice, a), 0);
}

Test(str_eq_simd, rotated_strings_are_not_equal, .timeout = 2)
{
	// same multiset of bytes, b's last byte equals a's first byte
	DECL_STR(a, "ab");
	DECL_STR(b, "ba");
	cr_assert_eq(kn_str_eq_simd(a, b), 0);

	DECL_STR(c, "abcdefghijklmnop");
	DECL_STR(d, "xxxxxxxxxxxxxxxa");
	cr_assert_eq(kn_str_eq_simd(c, d), 0);
}

// Every length 1..48 (covers 16B boundary, multi-block, tail), equal and with
// a single differing byte at every position.
Test(str_eq_simd, sweep_lengths_and_single_byte_differences, .timeout = 5)
{
	char a_buf[96], b_buf[96];

	for (size_t len = 1; len <= 48; len++) {
		memset(a_buf, 0, sizeof(a_buf));
		for (size_t i = 0; i < len; i++) a_buf[i] = (char)('a' + (i % 26));
		memcpy(b_buf, a_buf, sizeof(b_buf));

		str_t a = {.len = len, .offset_ptr = a_buf};
		str_t b = {.len = len, .offset_ptr = b_buf};
		cr_assert_eq(kn_str_eq_simd(a, b), 1, "len=%zu: identical buffers reported unequal", len);

		for (size_t pos = 0; pos < len; pos++) {
			char saved = b_buf[pos];
			b_buf[pos] = '0';
			cr_assert_eq(kn_str_eq_simd(a, b), 0,
				"len=%zu pos=%zu: differing byte not detected", len, pos);
			b_buf[pos] = saved;
		}
	}
}

Test(str_eq_simd, bytes_past_len_are_ignored, .timeout = 2)
{
	char a_buf[64] = "hello";
	char b_buf[64] = "hello";
	a_buf[5] = 'X'; // inside the 16B tail load, outside the logical string
	b_buf[5] = 'Y';
	str_t a = {.len = 5, .offset_ptr = a_buf};
	str_t b = {.len = 5, .offset_ptr = b_buf};
	cr_assert_eq(kn_str_eq_simd(a, b), 1);
}

// ---------------------------------------------------------------------------
// SIMD: kn_indexof_anychr_simd
// ---------------------------------------------------------------------------

Test(indexof_anychr_simd, finds_first_of_several_chars, .timeout = 2)
{
	DECL_STRING(s, 32, "hello world");
	DECL_STR(set, "ow");
	cr_assert_eq(kn_indexof_anychr_simd(&s, set, 0), 4);
}

Test(indexof_anychr_simd, respects_start_idx, .timeout = 2)
{
	DECL_STRING(s, 32, "hello world");
	DECL_STR(set, "o");
	cr_assert_eq(kn_indexof_anychr_simd(&s, set, 5), 7);
}

Test(indexof_anychr_simd, not_found, .timeout = 2)
{
	DECL_STRING(s, 32, "hello world");
	DECL_STR(set, "xyz");
	cr_assert_eq(kn_indexof_anychr_simd(&s, set, 0), -1);
}

Test(indexof_anychr_simd, invalid_arguments_return_minus_one, .timeout = 2)
{
	DECL_STRING(s, 32, "hello");
	DECL_STRING(empty, 32, "");
	DECL_STR(set, "h");
	DECL_STR(e, "");
	str_t null_set = {.len = 1, .offset_ptr = NULL};
	cr_assert_eq(kn_indexof_anychr_simd(&s, e, 0), -1);
	cr_assert_eq(kn_indexof_anychr_simd(&s, null_set, 0), -1);
	cr_assert_eq(kn_indexof_anychr_simd(&empty, set, 0), -1);
	cr_assert_eq(kn_indexof_anychr_simd(&s, set, 5), -1, "start_idx == len");
	cr_assert_eq(kn_indexof_anychr_simd(&s, set, 99), -1, "start_idx > len");
}

Test(indexof_anychr_simd, bytes_past_len_are_ignored, .timeout = 2)
{
	DECL_STRING(s, 32, "abc");
	s.data[5] = 'z'; // inside the 16B chunk, outside the logical string
	DECL_STR(set, "z");
	cr_assert_eq(kn_indexof_anychr_simd(&s, set, 0), -1);
}

// Target at every position for lengths around the 16/32 byte boundaries.
Test(indexof_anychr_simd, sweep_target_position, .timeout = 5)
{
	static const size_t lens[] = {1, 2, 15, 16, 17, 31, 32, 33, 40, 48};
	char buf[96];
	DECL_STR(set, "Z");

	for (size_t li = 0; li < sizeof(lens) / sizeof(lens[0]); li++) {
		size_t len = lens[li];

		string_t none = make_filled(buf, sizeof(buf), len, 'a');
		cr_assert_eq(kn_indexof_anychr_simd(&none, set, 0), -1, "len=%zu: false positive", len);

		for (size_t pos = 0; pos < len; pos++) {
			string_t s = make_filled(buf, sizeof(buf), len, 'a');
			s.data[pos] = 'Z';
			cr_assert_eq(kn_indexof_anychr_simd(&s, set, 0), (int)pos,
				"len=%zu pos=%zu", len, pos);
		}
	}
}

Test(indexof_anychr_simd, sweep_start_idx, .timeout = 5)
{
	char buf[96];
	const size_t len = 40;
	const size_t pos = 20;
	DECL_STR(set, "Z");

	for (size_t start = 0; start < len; start++) {
		string_t s = make_filled(buf, sizeof(buf), len, 'a');
		s.data[pos] = 'Z';
		int want = (start <= pos) ? (int)pos : -1;
		cr_assert_eq(kn_indexof_anychr_simd(&s, set, start), want, "start=%zu", start);
	}
}

// ---------------------------------------------------------------------------
// SIMD: kn_indexof_str_simd
// ---------------------------------------------------------------------------

Test(indexof_str_simd, match_at_start, .timeout = 2)
{
	DECL_STRING(s, 32, "hello world");
	DECL_STR(n, "hello");
	cr_assert_eq(kn_indexof_str_simd(&s, n, 0), 0);
}

Test(indexof_str_simd, match_in_middle, .timeout = 2)
{
	DECL_STRING(s, 32, "say hello there");
	DECL_STR(n, "hello");
	cr_assert_eq(kn_indexof_str_simd(&s, n, 0), 4);
}

Test(indexof_str_simd, match_at_very_end, .timeout = 2)
{
	DECL_STRING(s, 32, "hello world");
	DECL_STR(n, "world");
	cr_assert_eq(kn_indexof_str_simd(&s, n, 0), 6);
}

Test(indexof_str_simd, not_found, .timeout = 2)
{
	DECL_STRING(s, 32, "hello world");
	DECL_STR(n, "xyz");
	cr_assert_eq(kn_indexof_str_simd(&s, n, 0), -1);
}

Test(indexof_str_simd, first_char_matches_but_rest_does_not, .timeout = 2)
{
	DECL_STRING(s, 32, "xaxab");
	DECL_STR(n, "ab");
	cr_assert_eq(kn_indexof_str_simd(&s, n, 0), 3);
}

Test(indexof_str_simd, multiple_of_one_match_at_end, .timeout = 2)
{
	DECL_STRING(s, 32, "aaaaaab");
	DECL_STR(n, "ab");
	cr_assert_eq(kn_indexof_str_simd(&s, n, 0), 5);
}

Test(indexof_str_simd, false_start_only_returns_minus_one, .timeout = 2)
{
	DECL_STRING(s, 32, "xaxaxx");
	DECL_STR(n, "ab");
	cr_assert_eq(kn_indexof_str_simd(&s, n, 0), -1);
}

Test(indexof_str_simd, result_is_relative_to_string_start_with_start_idx, .timeout = 2)
{
	DECL_STRING(s, 32, "abab");
	DECL_STR(n, "ab");
	cr_assert_eq(kn_indexof_str_simd(&s, n, 1), 2);
}

Test(indexof_str_simd, invalid_arguments_return_minus_one, .timeout = 2)
{
	DECL_STRING(s, 32, "hello");
	DECL_STRING(empty, 32, "");
	DECL_STR(n, "he");
	DECL_STR(e, "");
	DECL_STR(longer, "hello world");
	str_t null_n = {.len = 2, .offset_ptr = NULL};
	cr_assert_eq(kn_indexof_str_simd(NULL, n, 0), -1);
	cr_assert_eq(kn_indexof_str_simd(&empty, n, 0), -1);
	cr_assert_eq(kn_indexof_str_simd(&s, e, 0), -1);
	cr_assert_eq(kn_indexof_str_simd(&s, null_n, 0), -1);
	cr_assert_eq(kn_indexof_str_simd(&s, longer, 0), -1);
}

// Needle "xyz" planted at every position in a haystack with no other 'x'.
Test(indexof_str_simd, sweep_needle_position, .timeout = 10)
{
	char buf[96];
	DECL_STR(n, "xyz");
	const size_t len = 40;

	for (size_t pos = 0; pos + 3 <= len; pos++) {
		string_t s = make_filled(buf, sizeof(buf), len, '.');
		memcpy(s.data + pos, "xyz", 3);
		cr_assert_eq(kn_indexof_str_simd(&s, n, 0), (int)pos, "pos=%zu", pos);
	}
}

Test(indexof_str_simd, stale_bytes_past_len_do_not_match, .timeout = 2)
{
	DECL_STRING(s, 32, "xxa");
	s.data[3] = 'b'; // inside the 16B chunk, outside the logical string
	DECL_STR(n, "ab");
	cr_assert_eq(kn_indexof_str_simd(&s, n, 0), -1);
}

// ---------------------------------------------------------------------------
// SIMD: kn_string_split_exc
// ---------------------------------------------------------------------------

Test(split_exc, invalid_arguments_return_one, .timeout = 2)
{
	DECL_STRING(s, 32, "a,b");
	DECL_STRING(empty, 32, "");
	DECL_STR(sep, ",");
	DECL_STR(e, "");
	str_t out[4] = {0};
	size_t n = 0;
	str_t null_sep = {.len = 1, .offset_ptr = NULL};

	cr_assert_eq(kn_string_split_exc(NULL, out, &n, sep), 1);
	cr_assert_eq(kn_string_split_exc(&empty, out, &n, sep), 1);
	cr_assert_eq(kn_string_split_exc(&s, NULL, &n, sep), 1);
	cr_assert_eq(kn_string_split_exc(&s, out, NULL, sep), 1);
	cr_assert_eq(kn_string_split_exc(&s, out, &n, e), 1);
	cr_assert_eq(kn_string_split_exc(&s, out, &n, null_sep), 1);
}

Test(split_exc, three_tokens, .timeout = 2)
{
	DECL_STRING(s, 32, "foo bar baz");
	DECL_STR(sep, " ");
	str_t out[8] = {0};
	size_t n = 0;

	cr_assert_eq(kn_string_split_exc(&s, out, &n, sep), 0);
	cr_assert_eq(n, 3);
	assert_str_is(out[0], "foo");
	assert_str_is(out[1], "bar");
	assert_str_is(out[2], "baz");
}

Test(split_exc, tokens_point_into_the_source_buffer, .timeout = 2)
{
	DECL_STRING(s, 32, "ab,cd");
	DECL_STR(sep, ",");
	str_t out[4] = {0};
	size_t n = 0;

	cr_assert_eq(kn_string_split_exc(&s, out, &n, sep), 0);
	cr_assert_eq(n, 2);
	cr_assert_eq(out[0].offset_ptr, s.data);
	cr_assert_eq(out[1].offset_ptr, s.data + 3);
}

Test(split_exc, no_separator_gives_one_token, .timeout = 2)
{
	DECL_STRING(s, 32, "abc");
	DECL_STR(sep, ",");
	str_t out[4] = {0};
	size_t n = 0;

	cr_assert_eq(kn_string_split_exc(&s, out, &n, sep), 0);
	cr_assert_eq(n, 1);
	assert_str_is(out[0], "abc");
}

Test(split_exc, any_of_several_separator_chars, .timeout = 2)
{
	DECL_STRING(s, 32, "a,bb;ccc");
	DECL_STR(sep, ",;");
	str_t out[8] = {0};
	size_t n = 0;

	cr_assert_eq(kn_string_split_exc(&s, out, &n, sep), 0);
	cr_assert_eq(n, 3);
	assert_str_is(out[0], "a");
	assert_str_is(out[1], "bb");
	assert_str_is(out[2], "ccc");
}

// The implementation skips runs of separators (no empty tokens).
Test(split_exc, consecutive_separators_yield_no_empty_tokens, .timeout = 2)
{
	DECL_STRING(s, 32, "a,,b");
	DECL_STR(sep, ",");
	str_t out[8] = {0};
	size_t n = 0;

	cr_assert_eq(kn_string_split_exc(&s, out, &n, sep), 0);
	cr_assert_eq(n, 2);
	assert_str_is(out[0], "a");
	assert_str_is(out[1], "b");
}

Test(split_exc, leading_separator_is_skipped, .timeout = 2)
{
	DECL_STRING(s, 32, ",ab,cd");
	DECL_STR(sep, ",");
	str_t out[8] = {0};
	size_t n = 0;

	cr_assert_eq(kn_string_split_exc(&s, out, &n, sep), 0);
	cr_assert_eq(n, 2);
	assert_str_is(out[0], "ab");
	assert_str_is(out[1], "cd");
}

Test(split_exc, trailing_separator_does_not_add_a_token, .timeout = 2)
{
	DECL_STRING(s, 32, "ab,cd,");
	DECL_STR(sep, ",");
	str_t out[8] = {0};
	size_t n = 0;

	cr_assert_eq(kn_string_split_exc(&s, out, &n, sep), 0);
	// cr_assert_eq(n, 2);
	cr_assert_eq(n, 2);
	assert_str_is(out[0], "ab");
	assert_str_is(out[1], "cd");
}

// Token boundaries crossing the 16B chunk boundary.
Test(split_exc, long_string_crossing_chunk_boundaries, .timeout = 2)
{
	DECL_STRING(s, 64, "0123456789abcde,fghijklmnopqrstu,vwxyz");
	DECL_STR(sep, ",");
	str_t out[8] = {0};
	size_t n = 0;

	cr_assert_eq(kn_string_split_exc(&s, out, &n, sep), 0);
	cr_assert_eq(n, 3);
	assert_str_is(out[0], "0123456789abcde");
	assert_str_is(out[1], "fghijklmnopqrstu");
	assert_str_is(out[2], "vwxyz");
}
