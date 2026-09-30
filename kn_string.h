#ifndef KN_INCLUDE_KN_STRING_H
#define KN_INCLUDE_KN_STRING_H

#include <stdlib.h>

// #ifdef __cplusplus
// extern "C" {
// #endif

#ifndef KN_STR_DEF
#ifdef KN_STRING_STATIC
#define KN_STR_DEF static
#else
#define KN_STR_DEF extern
#endif
#endif

// .data field is appended straight after .len and .capacity
typedef struct String_t {
	size_t len;
	size_t capacity;
	char *data;
} string_t;

// a slice of string not cstring
typedef struct Str_t {
	size_t len;
	char *offset_ptr;
} str_t;

// declarations

// gives an allocated string_t* with .len set to 0
KN_STR_DEF string_t *kn_string_malloc(size_t capacity);

// returns null on fail
KN_STR_DEF string_t *kn_string_malloc_cstring(size_t capacity, char *cstring);

// returns null on fail
KN_STR_DEF string_t *kn_create_cstring(void *dest_buffer, size_t capacity, char *cstring);

// returns null on fail
KN_STR_DEF string_t *kn_create_str(void *dest_buffer, size_t capacity, str_t slice);

KN_STR_DEF str_t kn_substring(string_t *src, size_t start_index, size_t length);

// returns 0 on success and 1 on fail
KN_STR_DEF int kn_append_str(string_t *dest, str_t slice);

// returns 0 on success and 1 on fail
KN_STR_DEF int kn_append_cstring(string_t *dest, char *cstring);

KN_STR_DEF str_t kn_tostr_cstring(char *cstring);

// returns an empty str_t if string is NULL
KN_STR_DEF str_t kn_tostr(string_t *string);

// returns number of elements concatenated
KN_STR_DEF int kn_concat(string_t *dest, str_t *array, size_t array_size);

// returns 1 if true and 0 if false
KN_STR_DEF int kn_contains_str(string_t *string, str_t slice);

//////////// uses stdio.h /////////////////////////////////

#ifndef KN_NO_STDIO

// uses calloc(), memcpy() and free()
KN_STR_DEF void kn_puts_str(str_t slice);

#endif // KN_NO_STDIO

//////////// SIMD /////////////////////////////////
#ifndef KN_NO_SIMD

// returns 1 if true and 0 if false
KN_STR_DEF int kn_str_eq_simd(str_t a, str_t b);

// returns the index of the first occurence and -1 if not found
// will read a multiple of 16 bytes of each string!
KN_STR_DEF int kn_indexof_anychr_simd(string_t *string, str_t chars, size_t start_idx);

// returns the index of the first occurence of substring and -1 if not found
// will read a multiple of 16 bytes of each string!
KN_STR_DEF int kn_indexof_str_simd(string_t *string, str_t substring, size_t start_idx);

// returns 0 on success and 1 on fail
KN_STR_DEF int kn_string_split_exc(string_t *src, str_t *dest, size_t *n_elements_out, str_t str_sep);

#endif // KN_NO_SIMD


// #ifdef __cplusplus
// }
// #endif

#endif // KN_INCLUDE_KN_STRING_H

// implementations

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

#include <immintrin.h>
#include <tmmintrin.h>
#include <emmintrin.h>
#include <mmintrin.h>
#include <smmintrin.h>

#define STR_ANY_CHR_OPTIONS _SIDD_UBYTE_OPS | _SIDD_CMP_EQUAL_ANY
#define STR_EQ_ORDERED_OPTIONS _SIDD_UBYTE_OPS | _SIDD_CMP_EQUAL_ORDERED
#endif /* KN_NO_SIMD */

KN_STR_DEF string_t *kn_string_malloc(size_t capacity) {
	if (capacity == 0) return NULL;

	size_t struct_size = sizeof(string_t);
	string_t *new = malloc(capacity + struct_size);

	if (new != NULL) {
		new->len = 0;
		new->capacity = capacity;
		new->data = (char *)(new + (sizeof(size_t) * 2));
		return new;
	}

	return NULL;
}

KN_STR_DEF string_t *kn_string_malloc_cstring(size_t capacity, char *cstring) {
	if ((cstring == NULL) || (capacity == 0)) return NULL;

	char *cstring_ptr = cstring;
	size_t cstring_len = 0;
	while (*cstring_ptr != '\0') {
		cstring_ptr++;
		cstring_len++;
	}

	if (cstring_len > capacity) return NULL;

	size_t struct_size = sizeof(string_t);
	string_t *new = malloc(capacity + struct_size);

	if (new != NULL) {
		new->len = cstring_len;
		new->capacity = capacity;
		new->data = (char *)(new + (sizeof(size_t) * 2));
		memcpy(new->data, cstring, cstring_len);
		return new;
	}

	return NULL;
}

KN_STR_DEF string_t *kn_create_cstring(void *dest_buffer, size_t capacity, char *cstring) {
	if ((dest_buffer == NULL) || (cstring == NULL) || (capacity == 0)) return NULL;

	char *cstring_ptr = cstring;
	size_t cstring_len = 0;
	while (*cstring_ptr != '\0') {
		cstring_ptr++;
		cstring_len++;
	}

	if (cstring_len > capacity) return NULL;

	string_t *new = (string_t *)dest_buffer;

	new->len = cstring_len;
	new->capacity = capacity;
	new->data = (char *)(new + (sizeof(size_t) * 2));
	memcpy(new->data, cstring, cstring_len);

	return new;
}

KN_STR_DEF string_t *kn_create_str(void *dest_buffer, size_t capacity, str_t slice) {
	if ((dest_buffer == NULL) || (capacity == 0)) return NULL;

	string_t *new = (string_t *)dest_buffer;

	new->len = slice.len;
	new->capacity = capacity;
	new->data = (char *)(new + (sizeof(size_t) * 2));
	memcpy(new->data, slice.offset_ptr, slice.len);

	return new;
}

KN_STR_DEF str_t kn_substring(string_t *src, size_t start_index, size_t length) {
	str_t new = {.len = ((start_index + length) <= src->len) ? length : src->len,
		.offset_ptr = (start_index < src->len) ? src->data + start_index : src->data};
	return new;
}

// WARNING: not sure about this
char *string_get_cstring(string_t *src) {
	char *new = src->data;
	new[src->len] = '\0';
	return new;
}

// returns 0 on success and 1 on fail
KN_STR_DEF int kn_append_str(string_t *dest, str_t slice) {
	if (dest->capacity < dest->len + slice.len) {
		return 1;
	}

	memmove(dest->data + dest->len, slice.offset_ptr, slice.len);
	dest->len += slice.len;

	return 0;
}

// returns 0 on success and 1 on fail
KN_STR_DEF int kn_append_cstring(string_t *dest, char *cstring) {
	if (dest == NULL) {
		return 1;
	}

	char *cstring_ptr = cstring;
	size_t cstring_len = 0;
	while (*cstring_ptr != '\0') {
		cstring_ptr++;
		cstring_len++;
	}

	if (dest->capacity < dest->len + cstring_len) {
		return 1;
	}

	memmove(dest->data + dest->len, cstring, cstring_len);
	dest->len += cstring_len;

	return 0;
}

KN_STR_DEF str_t kn_tostr_cstring(char *cstring) {
	char *cstring_ptr = cstring;
	size_t cstring_len = 0;
	while (*cstring_ptr != '\0') {
		cstring_ptr++;
		cstring_len++;
	}

	str_t new = {.len = cstring_len, .offset_ptr = cstring};
	
	return new;
}

// returns an empty str_t if string is NULL
KN_STR_DEF str_t kn_tostr(string_t *string) {
	str_t fail = {.len = 0, .offset_ptr = NULL};
	if (string == NULL) return fail;

	str_t new = {.len = string->len, .offset_ptr = string->data};
	
	return new;
}

// returns number of elements concatenated
KN_STR_DEF int kn_concat(string_t *dest, str_t *array, size_t array_size) {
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
KN_STR_DEF int kn_contains_str(string_t *string, str_t slice) {
	if ((string->data == NULL) || (string->len == 0)) return 0;
	if ((slice.offset_ptr == NULL) || (slice.len == 0)) return 0;
	if (string->len < slice.len) return 0;

	char *string_ptr = string->data;
	char *end_ptr = (string->data + string->len) - slice.len;
	int result = 1;
	while (string_ptr < end_ptr) {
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
KN_STR_DEF void kn_puts_str(str_t slice) {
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

// NOTE: takes a 16B chunk and sets the value of unused bytes to 0
static inline __m128i str_set_mask_cmp_simd(str_t chars) {
	__m128i zero_mask = _mm_setzero_si128();
	__mmask16 blend_mask = 0xFFFF;

	blend_mask = blend_mask << chars.len;
	__m128i output = _mm_loadu_epi8(chars.offset_ptr);
	output = _mm_mask_blend_epi8(blend_mask, output, zero_mask);

	return output;
}

// returns 1 if true and 0 if false
KN_STR_DEF int kn_str_eq_simd(str_t a, str_t b) {
	if ((a.offset_ptr == NULL) || (a.len == 0)) return 0;
	if ((b.offset_ptr == NULL) || (b.len == 0)) return 0;
	if (a.len != b.len) return 0;

	int result = 0;
	__m128i m_tmp_a, m_tmp_b, m_tmp_result;
	size_t idx = 0;
	size_t end_idx = a.len - (a.len % 16);

	while (idx < end_idx) {
		m_tmp_a = _mm_loadu_epi8(a.offset_ptr + idx);
		m_tmp_b = _mm_loadu_epi8(b.offset_ptr + idx);
		result = _mm_cmpistrc(m_tmp_a, m_tmp_b, STR_EQ_ORDERED_OPTIONS);
		if (result != 0) return 0;
		idx += 16;
	}
	if ((a.len % 16) == 0) return 1;

	__m128i zero_mask = _mm_setzero_si128();
	__mmask16 blend_mask = 0xFFFF;

	blend_mask = blend_mask << (a.len % 16);
	m_tmp_a = _mm_loadu_epi8(a.offset_ptr + idx);
	m_tmp_b = _mm_loadu_epi8(b.offset_ptr + idx);
	m_tmp_a = _mm_mask_blend_epi8(blend_mask, m_tmp_a, zero_mask);
	m_tmp_b = _mm_mask_blend_epi8(blend_mask, m_tmp_b, zero_mask);
	result = _mm_cmpistrc(m_tmp_a, m_tmp_b, STR_EQ_ORDERED_OPTIONS);

	return result ^= 1;
}

// returns the index of the first occurence and -1 if not found
// will read a multiple of 16 bytes of each string!
KN_STR_DEF int kn_indexof_anychr_simd(string_t *string, str_t chars, size_t start_idx) {
	int result = -1;
	if ((string->data == NULL) || (string->len == 0) || 
		(string->capacity < 16) || (string->len <= start_idx)) return result;
	if ((chars.offset_ptr == NULL) || (chars.len == 0)) return result;

	__m128i m_tmp;
	__m128i m_cmp_mask = str_set_mask_cmp_simd(chars);
	size_t idx = start_idx;
	size_t end_idx = string->len - ((string->len - start_idx) % 16);
	while (idx < end_idx) {
		m_tmp = _mm_loadu_epi8(string->data + idx);
		result = _mm_cmpistri(m_cmp_mask, m_tmp, STR_ANY_CHR_OPTIONS);
		if (result != 16) return result + idx;
		idx += 16;
	}
	if (string->len == idx) return -1;
	
	__m128i zero_mask = _mm_setzero_si128();
	__mmask16 blend_mask = 0xFFFF;

	blend_mask = blend_mask << (string->len - idx);
	m_tmp = _mm_loadu_epi8(string->data + idx);
	m_tmp = _mm_mask_blend_epi8(blend_mask, m_tmp, zero_mask);
	result = _mm_cmpistri(m_cmp_mask, m_tmp, STR_ANY_CHR_OPTIONS);
	if (result == 16) return -1;
	
	return result + idx;
}

// returns the index of the first occurence and -1 if not found
// will read a multiple of 16 bytes of each string!
static int kn_indexof_anychr_unsafe_simd(str_t *src, str_t chars) {
	int result = -1;
	__m128i m_tmp;
	__m128i m_cmp_mask = str_set_mask_cmp_simd(chars);
	size_t idx = 0;
	size_t end_idx = src->len - (src->len % 16);
	while (idx < end_idx) {
		m_tmp = _mm_loadu_epi8(src->offset_ptr + idx);
		result = _mm_cmpistri(m_cmp_mask, m_tmp, STR_ANY_CHR_OPTIONS);
		if (result != 16) return result + idx;
		idx += 16;
	}
	if ((src->len % 16) == 0) return -1;
	
	__m128i zero_mask = _mm_setzero_si128();
	__mmask16 blend_mask = 0xFFFF;

	blend_mask = blend_mask << (src->len % 16);
	m_tmp = _mm_loadu_epi8(src->offset_ptr + idx);
	m_tmp = _mm_mask_blend_epi8(blend_mask, m_tmp, zero_mask);
	result = _mm_cmpistri(m_cmp_mask, m_tmp, STR_ANY_CHR_OPTIONS);
	if (result == 16) return -1;
	
	return result + idx;
}

// TODO: string_cmp_simd function

// returns the index of the first occurence of substring and -1 if not found
// will read a multiple of 16 bytes of each string!
KN_STR_DEF int kn_indexof_str_simd(string_t *string, str_t substring, size_t start_idx) {
	if ((string == NULL) || (string->len == 0) || (substring.offset_ptr == NULL) || 
		(substring.len == 0) || (substring.len + start_idx > string->len)) return -1;

	str_t str_tmp = {.len = string->len, .offset_ptr = string->data + start_idx};
	str_t str_search = {.len = 1, .offset_ptr = substring.offset_ptr};

	int idx_found = 0;
	int idx = 0;
	int end_idx = string->len - substring.len;
	while (idx < end_idx) {
		str_tmp.len = end_idx - idx;
		idx_found = kn_indexof_anychr_unsafe_simd(&str_tmp, str_search);

		if (idx_found == -1) return -1;

		str_tmp.offset_ptr += idx_found;
		str_tmp.len = substring.len;
		if (kn_str_eq_simd(str_tmp, substring)) return idx + idx_found;

		idx += idx_found;
	}
	
	return -1;
}

// returns 0 on success and 1 on fail
KN_STR_DEF int kn_string_split_exc(string_t *src, str_t *dest, size_t *n_elements_out, str_t str_sep) {
	if ((src == NULL) || (src->data == NULL) || (src->len == 0)) return 1;
	if ((dest == NULL) || (n_elements_out == NULL)) return 1;
	if ((str_sep.offset_ptr == NULL) || (str_sep.len == 0)) return 1;

	char *current_ptr = src->data;
	char *end_ptr = src->data + src->len;
	str_t str_tmp = {.len = src->len};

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
	str_tmp.len = current_ptr - src->data;
	dest[idx_array] = str_tmp;

	*n_elements_out = idx_array + 1;

	return 0;
}

#endif // KN_NO_SIMD

// TODO: string_puts

#endif // KN_STRING_IMPLEMENTATION




