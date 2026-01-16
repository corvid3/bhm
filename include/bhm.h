#pragma once

#define BHM_NONE (-1u)

struct bhm;
typedef unsigned bhm_node;
typedef unsigned bhm_bookkeeping_info;

typedef unsigned (*bhm_hasher)(void* userdata);
typedef void (*bhm_deleter)(struct bhm*, bhm_node);

typedef bhm_node (*bhm_policy_select)(struct bhm*, void* userdata);
typedef void (*bhm_policy_insert_hook)(struct bhm*, void* userdata, bhm_node);
typedef void (*bhm_policy_remove_hook)(struct bhm*, void* userdata, bhm_node);

/* panic function called by bhm in case of internal failure
 * internal source line is provided for debugging/bug reports
 */
typedef void (*bhm_abort)(struct bhm*,
                          void* userdata,
                          int internal_source_line);

typedef void (*bhm_free)(struct bhm*,
                         void* userdata,
                         void* array,
                         bhm_bookkeeping_info* bk);

typedef struct bhm_allocator_out (*bhm_page_allocator)(struct bhm*,
                                                       void* userdata);

typedef struct bhm_allocator_out (*bhm_reallocator)(struct bhm*,
                                                    void* userdata,
                                                    void* array,
                                                    bhm_bookkeeping_info* bk);

/* return 1 on equal */
typedef int (*bhm_probe_keycmp)(void* lhs, void* rhs);

struct bhm_allocator_out
{
  void* data_array;
  bhm_bookkeeping_info* bk_array;
  unsigned size;
};

struct bhm_policy
{
  /* defaults to 0.75f */
  float max_load_factor;

  /* userdata to pass to the user policy functions */
  void* policy_data;

  bhm_abort abort;

  /* hook function ran whenever a node is inserted */
  bhm_policy_insert_hook insert_hook;

  /* hook function ran whenever a node is removed */
  bhm_policy_remove_hook remove_hook;

  /* function that is called whenever a tree runs out of space
   * in the middle of an insert operation. this function is
   * allowed to return an empty allocation, which will
   * in turn cause the tree to call the "free" function to try
   * and remove a value from the tree to create space for the
   * inserted function. if free is non-existent or fails,
   * then the insert operation shall fail.
   */
  bhm_reallocator resize;
  bhm_free free;
  bhm_policy_select select;
};

struct bhm
{
  char* ptr;
  bhm_bookkeeping_info* bk;
  unsigned nodesize;
  unsigned key_offset;
  unsigned size;
  unsigned capacity;
  /* capacity * policy.load_factor */
  unsigned max_size;
  bhm_hasher hasher;
  bhm_probe_keycmp keycmp;
  bhm_deleter deleter;
  struct bhm_policy policy;
};

struct bhm
bhm_create(unsigned node_size,
           unsigned key_offset,
           struct bhm_policy policy,
           bhm_deleter deleter,
           bhm_probe_keycmp key,
           bhm_hasher hasher);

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

static inline void
bhm_default_policy_free(struct bhm* tree,
                        void* user,
                        void* array,
                        bhm_bookkeeping_info* bk)
{
  (void)tree;
  (void)user;

  free(array);
  free(bk);
}

static inline struct bhm_allocator_out
bhm_default_policy_resize(struct bhm* bhm,
                          void* user,
                          void* array,
                          bhm_bookkeeping_info* bk)
{
  (void)user;

  struct bhm_allocator_out out;
  unsigned old_cap = bhm->capacity;
  unsigned new_cap = 0;
  if (old_cap == 0)
    new_cap = BHM_DEFAULT_CAPACITY;
  else
    new_cap = old_cap * 1.5;

  /* smallest allocation size is 32 nodes */
  new_cap = (new_cap < 32) ? 32 : new_cap;

  out.bk_array = realloc(bk, sizeof *bk * new_cap);
  out.data_array = realloc(array, bhm->nodesize * new_cap);
  out.size = new_cap;

  return out;
}

static inline void
bhm_default_abort(struct bhm* tree, void* userdata, int line_no)
{
  (void)tree;
  (void)userdata;
  fprintf(stderr, "bhm INTERNAL ABORT: line %i\n", line_no);
  abort();
}

static inline struct bhm_policy
bhm_create_default_policy()
{
  struct bhm_policy out;
  out.policy_data = 0;
  out.insert_hook = 0;
  out.remove_hook = 0;
  out.max_load_factor = 0.75f;
  out.abort = bhm_default_abort;
  out.resize = bhm_default_policy_resize;
  out.free = bhm_default_policy_free;
  out.select = 0;
  return out;
}

#endif

struct bhm_string
{
  char const* ptr;

  /* if -1u, use null delimiter */
  unsigned len;
};

static inline unsigned
bhm_string_hasher(struct bhm_string* string)
{
  unsigned h = 0;
  unsigned len = 0;
  if (string->len == -1u) {
    for (char const* c = string->ptr; *c; c++)
      len++;
    string->len = len;
  } else
    len = string->len;

  for (unsigned i = 0; i < string->len; i++)
    h = h * 31 + string->ptr[i];
  return h;
}

static inline int
bhm_string_cmp(struct bhm_string* lhs, struct bhm_string* rhs)
{
  unsigned lhsl = 0;
  unsigned rhsl = 0;
  if (lhs->len == -1u) {
    for (char const* c = lhs->ptr; *c; c++)
      lhsl++;
    lhs->len = lhsl;
  }

  if (rhs->len == -1u) {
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
