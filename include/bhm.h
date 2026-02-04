#pragma once

#define BHM_NONE (-1u)

struct bhm;
typedef unsigned bhm_node;
typedef unsigned bhm_bookkeeping_info;

enum bhm_allocation_request
{
  /* bhm is requesting that the capacity
   * of the internal buffers should grow.
   * the allocator should try to return newly allocated
   * buffers that are larger than the current capacity */
  BHM_GROW,

  /* bhm is requesting that the capacity of
   * the internal buffers should shrink.
   * the allocator should try to return newly allocated
   * buffers that are smaller than the current capacity,
   * but larger than the size. */
  BHM_SHRINK,
};

typedef unsigned (*bhm_hasher)(void* userdata, void* key);
typedef void (*bhm_deleter)(struct bhm*, bhm_node);
typedef bhm_node (*bhm_policy_select)(struct bhm*);
typedef void (*bhm_policy_insert_hook)(struct bhm*, bhm_node);
typedef void (*bhm_policy_remove_hook)(struct bhm*, bhm_node);

/* panic function called by bhm in case of internal failure
 * internal source line is provided for debugging/bug reports
 */
typedef void (*bhm_abort)(struct bhm*, int internal_source_line);

/* callback that requests the internal bhm buffers
 * are to be freed (bhm->ptr & bhm->bk) */
typedef void (*bhm_free)(struct bhm*);

typedef struct bhm_allocator_out (
  *bhm_allocator)(struct bhm const*, enum bhm_allocation_request req);

/* return 1 on equal, 0 otherwise */
typedef int (*bhm_probe)(void* userdata, void* lhs, void* rhs);

struct bhm_allocator_out
{
  void* ptr;
  bhm_bookkeeping_info* bk;
  unsigned size;
};

struct bhm_policy
{
  /* at which % of array fullness doesf the
   * implementation try to grow the array
   * good value to use is 0.75f */
  float max_load_factor;

  /* at which % of array fullness does the
   * implementation try to shrink the array
   * good value to use is 0.25f
   * set to 0.0f to disable shrinking
   */
  float min_load_factor;

  bhm_abort abort;
  bhm_policy_insert_hook insert_hook;
  bhm_policy_remove_hook remove_hook;

  /* function that is called whenever a tree runs out of space
   * in the middle of an insert operation. this function is
   * allowed to return an empty allocation, which will
   * in turn cause the tree to call the "free" function to try
   * and remove a value from the tree to create space for the
   * inserted function. if free is non-existent or fails,
   * then the insert operation shall fail.
   */
  bhm_policy_select select;

  /* the allocator should return newly allocated buffers,
   * not releasing or reusing the previous internal buffer */
  bhm_allocator alloc;
  bhm_free free;
};

/* typeinfo for the member type
 * of a given bhm */
struct bhm_type
{
  unsigned membs;
  unsigned keyoff;
  bhm_hasher hasher;
  bhm_probe keycmp;
  bhm_deleter deleter;
};

struct bhm
{
  char* ptr;
  bhm_bookkeeping_info* bk;
  void* userdata;
  unsigned size;
  unsigned capacity;
  struct bhm_policy const* _policy;
  struct bhm_type const* _type;
};

#define bhm_usage(bhm)                                                         \
  ((bhm).capacity * (sizeof(bhm_bookkeeping_info) + (bhm)._type->membs))

#define bhm_foreach(bhm, idx)                                                  \
  for (bhm_node idx = 0; (idx) < (bhm).capacity; (idx)++)                      \
    if ((bhm).bk[idx] == BHM_NONE)                                             \
      continue;                                                                \
    else

struct bhm
bhm_create(struct bhm_type const* type, struct bhm_policy const* policy);

void
bhm_destroy(struct bhm*);

bhm_node
bhm_insert(struct bhm*, void* data);

bhm_node
bhm_find(struct bhm*, void* key);

void*
bhm_get(struct bhm*, bhm_node);

/* returns NULL if not found */
void*
bhm_find_get(struct bhm*, void* key);

void
bhm_remove(struct bhm*, void* key);

#ifndef BHM_NO_STDLIB
#include <stdio.h>
#include <stdlib.h>

#ifndef BHM_DEFAULT_CAPACITY
#define BHM_DEFAULT_CAPACITY 64
#endif

#ifndef BHM_DEFAULT_LOAD_FACTOR
#define BHM_DEFAULT_LOAD_FACTOR 0.8
#endif

#ifndef BHM_DEFAULT_MIN_LOAD_FACTOR
#define BHM_DEFAULT_MIN_LOAD_FACTOR 0.33
#endif

#ifndef BHM_DEFAULT_CAPACITY_GROWTH
#define BHM_DEFAULT_CAPACITY_GROWTH (1.5f)
#endif

#ifndef BHM_DEFAULT_CAPACITY_SHRINK
#define BHM_DEFAULT_CAPACITY_SHRINK (0.5f)
#endif

#ifndef BHM_DEFAULT_MIN_CAPACITY
#define BHM_DEFAULT_MIN_CAPACITY 24
#endif

static inline void
bhm_default_policy_free(struct bhm* bhm)
{
  free(bhm->ptr);
  free(bhm->bk);
}

static inline struct bhm_allocator_out
bhm_default_policy_resize(struct bhm const* bhm,
                          enum bhm_allocation_request req)
{
  struct bhm_allocator_out out;
  unsigned old_cap = bhm->capacity;
  unsigned new_cap = 0;

  switch (req) {
    case BHM_GROW:
      if (old_cap == 0)
        new_cap = BHM_DEFAULT_CAPACITY;
      else
        new_cap = BHM_DEFAULT_CAPACITY_GROWTH * (float)old_cap;
      break;

    case BHM_SHRINK:
      if (old_cap != 0)
        new_cap = BHM_SHRINK * old_cap;
      break;
  }

  /* smallest allocation size is 32 nodes */
  new_cap =
    (new_cap < BHM_DEFAULT_MIN_CAPACITY) ? BHM_DEFAULT_MIN_CAPACITY : new_cap;
  out.bk = malloc(sizeof(bhm_bookkeeping_info) * new_cap);
  out.ptr = malloc((unsigned long)new_cap * bhm->_type->membs);
  out.size = new_cap;
  return out;
}

static inline void
bhm_default_abort(struct bhm* tree, int line_no)
{
  (void)tree;
  fprintf(stderr, "bhm INTERNAL ABORT: line %i\n", line_no);
  abort();
}

static inline struct bhm_policy
bhm_create_default_policy()
{
  struct bhm_policy out;
  out.insert_hook = 0;
  out.remove_hook = 0;
  out.max_load_factor = BHM_DEFAULT_LOAD_FACTOR;
  out.min_load_factor = BHM_DEFAULT_MIN_LOAD_FACTOR;
  out.abort = bhm_default_abort;
  out.alloc = bhm_default_policy_resize;
  out.free = bhm_default_policy_free;
  out.select = 0;
  return out;
}

#endif

struct bhm_string
{
  char* ptr;

  /* if -1u, use null delimiter */
  unsigned len;
};

static inline unsigned
bhm_string_hasher(struct bhm_string* string)
{
  unsigned h = 0;
  unsigned len = 0;

  if (string->len == -1U) {
    for (char const* c = string->ptr; *c; c++)
      len++;
    string->len = len;
  } else {
    len = string->len;
  }

  int const exp = 31;

  for (unsigned i = 0; i < string->len; i++)
    h = h * exp + string->ptr[i];
  return h;
}

static inline int
bhm_string_cmp(struct bhm_string* lhs, struct bhm_string* rhs)
{
  unsigned lhsl = 0;
  unsigned rhsl = 0;
  if (lhs->len == -1U) {
    for (char const* c = lhs->ptr; *c; c++)
      lhsl++;
    lhs->len = lhsl;
  }

  if (rhs->len == -1U) {
    for (char const* c = rhs->ptr; *c; c++)
      rhsl++;
    rhs->len = rhsl;
  }

  if (rhsl != lhsl)
    return 0;

  for (unsigned i = 0; i < lhsl; i++)
    if (lhs->ptr[i] != rhs->ptr[i])
      return 0;

  return 1;
}
