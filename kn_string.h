/* kn_string - v0.2
 *
 *Do this:
      #define KN_STRING_IMPLEMENTATION
   before you include this file in *one* C or C++ file to create the implementation.

   // i.e. it should look like this:
   #include ...
   #include ...
   #include ...
   #define KN_STRING_IMPLEMENTATION
   #include "kn_string.h"

   You can #define KN_NO_STDIO and KN_NO_SIMD to avoid using that
*/

#ifndef KN_INCLUDE_KN_STRING_H
#define KN_INCLUDE_KN_STRING_H

#include <stdlib.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef KN_STR_DEF
#ifdef KN_STRING_STATIC
#define KN_STR_DEF static
#else
#define KN_STR_DEF extern
#endif
#endif

typedef struct Stringt {
	size_t len;
	size_t capacity;
	char *data;
}stringt;

// a slice of string not cstring
typedef struct Strt {
	size_t len;
	char *offset_ptr;
}strt;

typedef struct Slicet {
	size_t len;
	uint8_t *data;
}slicet;

// declarations

// gives an allocated string_t* with .len set to 0
KN_STR_DEF stringt *kn_string_malloc(size_t capacity);

// returns null on fail
KN_STR_DEF stringt *kn_string_malloc_cstring(size_t capacity, char *cstring);

// returns null on fail
KN_STR_DEF stringt *kn_create_cstring(void *dest_buffer, size_t capacity, char *cstring);

// returns null on fail
KN_STR_DEF stringt *kn_create_str(void *dest_buffer, size_t capacity, strt slice);

KN_STR_DEF strt kn_substring(stringt *src, size_t start_index, size_t length);

// returns 0 on success and 1 on fail
KN_STR_DEF int kn_append_str(stringt *dest, strt slice);

// returns 0 on success and 1 on fail
KN_STR_DEF int kn_append_cstring(stringt *dest, char *cstring);

KN_STR_DEF strt kn_tostr_cstring(char *cstring);

// returns an empty str_t if string is NULL
KN_STR_DEF strt kn_tostr(stringt *string);

// returns number of elements concatenated
KN_STR_DEF int kn_concat(stringt *dest, strt *array, size_t array_size);

// returns 1 if true and 0 if false
KN_STR_DEF int kn_contains_str(stringt *string, strt slice);

//////////// uses stdio.h /////////////////////////////////

#ifndef KN_NO_STDIO

// uses calloc(), memcpy() and free()
KN_STR_DEF void kn_puts_str(strt slice);

#endif // KN_NO_STDIO

//////////// SIMD /////////////////////////////////
#ifndef KN_NO_SIMD

// returns 1 if true and 0 if false
KN_STR_DEF int kn_str_eq_simd(strt a, strt b);

// returns 1 if true and 0 if false
KN_STR_DEF int kn_slice_eq_simd(slicet a, slicet b);

// returns the index of the first occurence and -1 if not found
// will read a multiple of 16 bytes of each string!
KN_STR_DEF int kn_indexof_anychr_simd(stringt *string, strt chars, size_t start_idx);

// returns the index of the first occurence of substring and -1 if not found
// will read a multiple of 16 bytes of each string!
KN_STR_DEF int kn_indexof_str_simd(stringt *string, strt substring, size_t start_idx);

// returns 0 on success and 1 on fail
KN_STR_DEF int kn_string_split_exc_simd(stringt *src, strt *dest, size_t *n_elements_out, strt str_sep);

#endif // KN_NO_SIMD


#ifdef __cplusplus
}
#endif

#endif // KN_INCLUDE_KN_STRING_H

//////////// Implementations /////////////////////////////////

#define KN_STRING_IMPLEMENTATION
#ifdef KN_STRING_IMPLEMENTATION

#include <stdlib.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifndef KN_NO_STDIO
#include <stdio.h>

#endif /* ifndef KN_NO_STDIO */

#ifndef KN_NO_SIMD

#include <emmintrin.h>
#include <nmmintrin.h>
#include <mmintrin.h>
#include <smmintrin.h>

#define STR_ANY_CHR_OPTIONS _SIDD_UBYTE_OPS | _SIDD_CMP_EQUAL_ANY
// #define STR_EQ_ORDERED_OPTIONS _SIDD_UBYTE_OPS | _SIDD_CMP_EQUAL_ORDERED
// #define STR_EQ_EACH_OPTIONS _SIDD_UBYTE_OPS | _SIDD_CMP_EQUAL_EACH
#endif /* KN_NO_SIMD */

KN_STR_DEF stringt *kn_string_malloc(size_t capacity) {
	if (capacity == 0) return NULL;

	stringt *new = malloc(sizeof(stringt) + capacity);

	if (new != NULL) {
		char *data_ptr = (char *)new;
		new->len = 0;
		new->capacity = capacity;
		new->data = data_ptr + sizeof(stringt);
		return new;
	}

	return NULL;
}

KN_STR_DEF stringt *kn_string_malloc_cstring(size_t capacity, char *cstring) {
	if ((cstring == NULL) || (capacity == 0)) return NULL;

	char *cstring_ptr = cstring;
	size_t cstring_len = 0;
	while (*cstring_ptr != '\0') {
		cstring_ptr++;
		cstring_len++;
	}

	if (cstring_len > capacity) return NULL;

	stringt *new = malloc(sizeof(stringt) + capacity);

	if (new != NULL) {
		char *data_ptr = (char *)new;
		new->len = cstring_len;
		new->capacity = capacity;
		new->data = data_ptr + sizeof(stringt);
		memmove(new->data, cstring, cstring_len);
		return new;
	}

	return NULL;
}

KN_STR_DEF stringt *kn_create_cstring(void *dest_buffer, size_t capacity, char *cstring) {
	if ((dest_buffer == NULL) || (cstring == NULL) || (capacity == 0)) return NULL;

	char *cstring_ptr = cstring;
	size_t cstring_len = 0;
	while (*cstring_ptr != '\0') {
		cstring_ptr++;
		cstring_len++;
	}

	if (cstring_len > capacity) return NULL;

	stringt *new = (stringt *)dest_buffer;

	char *data_ptr = (char *)new;
	new->len = cstring_len;
	new->capacity = capacity;
	new->data = data_ptr + sizeof(stringt);
	memmove(new->data, cstring, cstring_len);

	return new;
}

KN_STR_DEF stringt *kn_create_str(void *dest_buffer, size_t capacity, strt slice) {
	if ((dest_buffer == NULL) || (slice.offset_ptr == NULL) || (capacity == 0) || (capacity < slice.len)) return NULL;

	stringt *new = (stringt *)dest_buffer;

	char *data_ptr = (char *)new;
	new->len = slice.len;
	new->capacity = capacity;
	new->data = data_ptr + sizeof(stringt);
	memmove(new->data, slice.offset_ptr, slice.len);

	return new;
}

KN_STR_DEF strt kn_substring(stringt *src, size_t start_index, size_t length) {
	int cond = (((start_index + length) <= src->len) && (src != NULL)) ? 1 : 0;
	strt new = {.len = (cond) ? length : 0,
		.offset_ptr = (cond) ? src->data + start_index : NULL};

	return new;
}

// WARNING: not sure about this
// char *string_get_cstring(string_t *src) {
// 	char *new = src->data;
// 	new[src->len] = '\0';
// 	return new;
// }

// returns 0 on success and 1 on fail
KN_STR_DEF int kn_append_str(stringt *dest, strt slice) {
	if ((dest == NULL) || (dest->data == NULL) || 
		(slice.offset_ptr == NULL) || 
		(dest->capacity < (dest->len + slice.len)))
		return 1;

	memmove(dest->data + dest->len, slice.offset_ptr, slice.len);
	dest->len += slice.len;

	return 0;
}

// returns 0 on success and 1 on fail
KN_STR_DEF int kn_append_cstring(stringt *dest, char *cstring) {
	if ((dest == NULL) || (cstring == NULL) || (dest->data == NULL)) {
		return 1;
	}

	char *cstring_ptr = cstring;
	size_t cstring_len = 0;
	while (*cstring_ptr != '\0') {
		cstring_ptr++;
		cstring_len++;
	}

	if (dest->capacity < (dest->len + cstring_len)) {
		return 1;
	}

	memmove(dest->data + dest->len, cstring, cstring_len);
	dest->len += cstring_len;

	return 0;
}

KN_STR_DEF strt kn_tostr_cstring(char *cstring) {
	char *cstring_ptr = cstring;
	size_t cstring_len = 0;
	while (*cstring_ptr != '\0') {
		cstring_ptr++;
		cstring_len++;
	}

	strt new = {.len = cstring_len, .offset_ptr = cstring};
	
	return new;
}

// returns an empty str_t if string is NULL
KN_STR_DEF strt kn_tostr(stringt *string) {
	strt fail = {.len = 0, .offset_ptr = NULL};
	if (string == NULL) return fail;

	strt new = {.len = string->len, .offset_ptr = string->data};
	
	return new;
}

// returns number of elements concatenated
KN_STR_DEF int kn_concat(stringt *dest, strt *array, size_t array_size) {
	if ((dest == NULL) || (array == NULL)) return 0;

	size_t capacity_left = dest->capacity - dest->len;
	for (size_t i = 0; i < array_size; i++) {
		if (array[i].len > capacity_left) {
			return i;
		}
		memmove(dest->data + dest->len, array[i].offset_ptr, array[i].len);
		dest->len += array[i].len;
		capacity_left -= array[i].len;
	}
	return array_size;
}

// returns 1 if true
KN_STR_DEF int kn_contains_str(stringt *string, strt slice) {
	if ((string->data == NULL) || (string->len == 0)) return 0;
	if ((slice.offset_ptr == NULL) || (slice.len == 0)) return 0;
	if (string->len < slice.len) return 0;

	char *string_ptr = string->data;
	char *end_ptr = (string->data + string->len) - slice.len;
	int result = 1;
	while (string_ptr <= end_ptr) {
		if (*string_ptr == *slice.offset_ptr) {
			result = strncmp(string_ptr, slice.offset_ptr, slice.len);
			if (result == 0) return 1;
		}
		string_ptr++;
	}
	
	return 0;
}

#ifndef KN_NO_STDIO

// uses calloc(), memcpy() and free()
KN_STR_DEF void kn_puts_str(strt slice) {
	if (slice.offset_ptr == NULL || slice.len == 0) {
		puts("");
		return;
	}
	char *string = calloc(slice.len + 1, sizeof(char));

	if (string == NULL) {
		puts("kn_puts_str() NULL ptr");
		return;
	}

	memcpy(string, slice.offset_ptr, slice.len);
	puts(string);
	free(string);
}

#endif /* ifndef KN_NO_STDIO */

// TODO: string_contains_anychr(string_t *string, str_t chars)

// NOTE: SIMD versions -------------------------------------------

#ifndef KN_NO_SIMD

// 0xFF in the first n bytes, 0x00 in the rest. Valid for n in 0..16.
static inline __m128i str_prefix_mask_sse(size_t n) {
	const __m128i iota = _mm_setr_epi8(0, 1, 2, 3, 4, 5, 6, 7,
		8, 9, 10, 11, 12, 13, 14, 15);
	return _mm_cmplt_epi8(iota, _mm_set1_epi8((char)n));
}

// NOTE: takes a 16B chunk and sets the value of unused bytes to 0
static inline __m128i str_set_mask_cmp_simd(strt chars) {
	size_t n = (chars.len < 16) ? chars.len : 16;
	__m128i output = _mm_loadu_si128((__m128i_u *)chars.offset_ptr);

	return _mm_and_si128(output, str_prefix_mask_sse(n));
}

// returns 1 if true and 0 if false
KN_STR_DEF int kn_str_eq_simd(strt a, strt b) {
	if ((a.offset_ptr == NULL) || (a.len == 0)) return 0;
	if ((b.offset_ptr == NULL) || (b.len == 0)) return 0;
	if (a.len != b.len) return 0;

	int result = 0;
	__m128i m_tmp_a, m_tmp_b, m_tmp_result;
	__m128i ones_mask = _mm_set1_epi8(0xFF);
	size_t idx = 0;
	size_t end_idx = a.len - (a.len % 16);

	while (idx < end_idx) {
		m_tmp_a = _mm_loadu_si128((__m128i_u *)(a.offset_ptr + idx));
		m_tmp_b = _mm_loadu_si128((__m128i_u *)(b.offset_ptr + idx));
		m_tmp_result = _mm_xor_si128(m_tmp_a, m_tmp_b);
		result = _mm_test_all_zeros(ones_mask, m_tmp_result);
		if (result == 0) return 0;
		idx += 16;
	}
	if ((a.len % 16) == 0) {
		return 1;
	}

	m_tmp_a = _mm_loadu_si128((__m128i_u *)(a.offset_ptr + idx));
	m_tmp_b = _mm_loadu_si128((__m128i_u *)(b.offset_ptr + idx));
	m_tmp_result = _mm_xor_si128(m_tmp_a, m_tmp_b);
	result = _mm_test_all_zeros(str_prefix_mask_sse(a.len % 16), m_tmp_result);

	return result;
}

// returns 1 if true and 0 if false
KN_STR_DEF int kn_slice_eq_simd(slicet a, slicet b) {
	if ((a.data == NULL) || (a.len == 0)) return 0;
	if ((b.data == NULL) || (b.len == 0)) return 0;
	if (a.len != b.len) return 0;

	int result = 0;
	__m128i m_tmp_a, m_tmp_b, m_tmp_result;
	__m128i ones_mask = _mm_set1_epi8(0xFF);
	size_t idx = 0;
	size_t end_idx = a.len - (a.len % 16);

	while (idx < end_idx) {
		m_tmp_a = _mm_loadu_si128((__m128i_u *)(a.data + idx));
		m_tmp_b = _mm_loadu_si128((__m128i_u *)(b.data + idx));
		m_tmp_result = _mm_xor_si128(m_tmp_a, m_tmp_b);
		result = _mm_test_all_zeros(ones_mask, m_tmp_result);
		if (result == 0) return 0;
		idx += 16;
	}
	if ((a.len % 16) == 0) {
		return 1;
	}

	m_tmp_a = _mm_loadu_si128((__m128i_u *)(a.data + idx));
	m_tmp_b = _mm_loadu_si128((__m128i_u *)(b.data + idx));
	m_tmp_result = _mm_xor_si128(m_tmp_a, m_tmp_b);
	result = _mm_test_all_zeros(str_prefix_mask_sse(a.len % 16), m_tmp_result);

	return result;
}

// returns the index of the first occurence and -1 if not found
// will read a multiple of 16 bytes of each string!
KN_STR_DEF int kn_indexof_anychr_simd(stringt *string, strt chars, size_t start_idx) {
	int result = -1;
	if ((string->data == NULL) || (string->len == 0) || 
		(string->capacity < 16) || (string->len <= start_idx)) return result;
	if ((chars.offset_ptr == NULL) || (chars.len == 0)) return result;

	__m128i m_tmp;
	__m128i m_cmp_mask = str_set_mask_cmp_simd(chars);
	size_t idx = start_idx;
	size_t end_idx = string->len - ((string->len - start_idx) % 16);
	while (idx < end_idx) {
		m_tmp = _mm_loadu_si128((__m128i_u *)(string->data + idx));
		result = _mm_cmpistri(m_cmp_mask, m_tmp, STR_ANY_CHR_OPTIONS);
		if (result != 16) return result + idx;
		idx += 16;
	}
	if (string->len == idx) return -1;
	
	m_tmp = _mm_loadu_si128((__m128i_u *)(string->data + idx));
	m_tmp = _mm_and_si128(m_tmp, str_prefix_mask_sse(string->len - idx));
	result = _mm_cmpistri(m_cmp_mask, m_tmp, STR_ANY_CHR_OPTIONS);
	if (result == 16) return -1;
	
	return result + idx;
}

// returns the index of the first occurence and -1 if not found
// will read a multiple of 16 bytes of each string!
static int kn_indexof_anychr_unsafe_simd(strt *src, strt chars) {
	int result = -1;
	__m128i m_tmp;
	__m128i m_cmp_mask = str_set_mask_cmp_simd(chars);
	size_t idx = 0;
	size_t end_idx = src->len - (src->len % 16);
	while (idx < end_idx) {
		m_tmp = _mm_loadu_si128((__m128i_u *)(src->offset_ptr + idx));
		result = _mm_cmpistri(m_cmp_mask, m_tmp, STR_ANY_CHR_OPTIONS);
		if (result != 16) return result + idx;
		idx += 16;
	}
	if ((src->len % 16) == 0) return -1;
	
	m_tmp = _mm_loadu_si128((__m128i_u *)(src->offset_ptr + idx));
	m_tmp = _mm_and_si128(m_tmp, str_prefix_mask_sse(src->len - idx));
	result = _mm_cmpistri(m_cmp_mask, m_tmp, STR_ANY_CHR_OPTIONS);
	if (result == 16) return -1;
	
	return result + idx;
}

// TODO: kn_string_cmp_simd function

// returns the index of the first occurence of substring and -1 if not found
// will read a multiple of 16 bytes of each string!
KN_STR_DEF int kn_indexof_str_simd(stringt *string, strt substring, size_t start_idx) {
	if ((string == NULL) || (string->len == 0) || (substring.offset_ptr == NULL) || 
		(substring.len == 0) || (substring.len + start_idx > string->len)) return -1;

	strt str_tmp = {.len = string->len - start_idx, .offset_ptr = string->data + start_idx};
	strt str_search = {.len = 1, .offset_ptr = substring.offset_ptr};

	int idx = start_idx;
	int end_idx = (string->len - substring.len) + 1;
	// int end_idx = string->len;
	int idx_found = 0;
	while (idx <= end_idx) {
		str_tmp.offset_ptr = string->data + idx;
		str_tmp.len = substring.len;
		if (kn_str_eq_simd(str_tmp, substring)) return idx;

		idx++;
		str_tmp.offset_ptr = string->data + idx;
		str_tmp.len = end_idx - idx;
		idx_found = kn_indexof_anychr_unsafe_simd(&str_tmp, str_search);

		if (idx_found == -1) return -1;

		idx += idx_found;
	}

	// if (kn_str_eq_simd(str_tmp, substring)) return idx;
	
	return -1;
}

// returns 0 on success and 1 on fail
KN_STR_DEF int kn_string_split_exc_simd(stringt *src, strt *dest, size_t *n_elements_out, strt str_sep) {
	if ((src == NULL) || (src->data == NULL) || (src->len == 0)) return 1;
	if ((dest == NULL) || (n_elements_out == NULL)) return 1;
	if ((str_sep.offset_ptr == NULL) || (str_sep.len == 0)) return 1;

	char *current_ptr = src->data;
	char *end_ptr = src->data + src->len;
	strt str_tmp = {.len = src->len};

	int idx_found = 0;
	size_t idx_array = 0;
	while (current_ptr < end_ptr) {
		str_tmp.offset_ptr = current_ptr;
		str_tmp.len = end_ptr - current_ptr;
		idx_found = kn_indexof_anychr_unsafe_simd(&str_tmp, str_sep);

		if (idx_found == 0) {
			current_ptr++;
			continue;
		}
		if (idx_found == -1) break;

		current_ptr += idx_found;
		str_tmp.len = idx_found;
		dest[idx_array++] = str_tmp;
	}

	str_tmp.offset_ptr = current_ptr;
	str_tmp.len = end_ptr - current_ptr;
	if ((end_ptr - current_ptr) == 0) {
		*n_elements_out = idx_array;
		return 0;
	}

	dest[idx_array] = str_tmp;
	*n_elements_out = idx_array + 1;

	return 0;
}

#endif // KN_NO_SIMD

#endif // KN_STRING_IMPLEMENTATION




