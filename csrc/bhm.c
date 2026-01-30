#include "bhm.h"

#include <stddef.h>

#ifndef NULL
#define NULL (0)
#endif

#define assertb(bhm, expr)                                                     \
  if (!(expr))                                                                 \
  ((bhm)->_policy->abort(bhm, __LINE__))

struct bhm
bhm_create(struct bhm_type const* type, struct bhm_policy const* policy)
{
  struct bhm out;
  out.ptr = NULL;
  out.bk = NULL;
  out.size = 0;
  out.capacity = 0;
  out._type = type;
  out._policy = policy;
  return out;
}

void
bhm_destroy(struct bhm* bhm)
{
  if (bhm->_type->deleter) {
    for (unsigned i = 0; i < bhm->capacity; i++)
      if (bhm->bk[i] != BHM_NONE)
        bhm->_type->deleter(bhm, i);
  }

  bhm->_policy->free(bhm);
}

static inline void*
at(struct bhm* bhm, bhm_node idx)
{
  return bhm->ptr + (size_t)(bhm->_type->membs * idx);
}

static inline void*
get_key(struct bhm* bhm, void* data)
{
  return (char*)data + bhm->_type->keyoff;
}

static inline unsigned
hashk(struct bhm* bhm, void* key)
{
  unsigned hash = bhm->_type->hasher(key);
  /* -1 is a reserved value */
  if (hash == -1U)
    hash -= 1;
  return hash;
}

static inline float
clf(struct bhm const* restrict bhm)
{
  return (float)bhm->size / (float)bhm->capacity;
}

/* FIXME: rehash can potentially incur infinite recursion
 * because of the call to bhm_insert. fix that later */

/* rehashes a hash map from a new allocation.
 * mutates bhm */
static void
rehash(struct bhm* bhm, struct bhm_allocator_out new_alloc)
{
  assertb(bhm, new_alloc.size > bhm->size);
  assertb(bhm, new_alloc.ptr);
  assertb(bhm, new_alloc.bk);

  struct bhm new;
  new.ptr = new_alloc.ptr;
  new.bk = new_alloc.bk;
  new.capacity = new_alloc.size;
  new.size = 0;
  new.userdata = bhm->userdata;
  new._policy = bhm->_policy;
  new._type = bhm->_type;

  for (bhm_node i = 0; i < new_alloc.size; i++)
    new.bk[i] = BHM_NONE;

  for (bhm_node i = 0; i < bhm->size; i++) {
    if (bhm->bk[i] == BHM_NONE)
      continue;
    bhm_insert(&new, at(bhm, i));
  }

  bhm_destroy(bhm);
  *bhm = new;
}

bhm_node
bhm_insert(struct bhm* bhm, void* data)
{
  if (bhm->capacity == 0 || clf(bhm) >= bhm->_policy->max_load_factor)
    rehash(bhm, bhm->_policy->alloc(bhm, BHM_GROW));

  assertb(bhm, bhm->size < bhm->capacity);

  unsigned const hash = hashk(bhm, get_key(bhm, data));

  /* linear probing */
  bhm_node idx = hash % bhm->capacity;
  while (bhm->bk[idx] != BHM_NONE) {
    /* replacement algorithm */
    if (bhm->_type->keycmp(
          bhm, get_key(bhm, at(bhm, idx)), get_key(bhm, data)) == 0)
      break;

    idx = (idx + 1 > bhm->capacity) ? 0 : idx + 1;
  }

  bhm->bk[idx] = hash;
  __builtin_memcpy(
    bhm->ptr + (size_t)(idx * bhm->_type->membs), data, bhm->_type->membs);
  bhm->size++;

  return idx;
}

bhm_node
bhm_find(struct bhm* bhm, void* key)
{
  if (bhm->size == 0)
    return BHM_NONE;

  assertb(bhm, bhm->size < bhm->capacity);

  unsigned idx = hashk(bhm, key) % bhm->capacity;
  while (bhm->bk[idx] != BHM_NONE) {
    if (bhm->_type->keycmp(bhm, key, at(bhm, idx)) == 0)
      return idx;

    idx = (idx + 1 > bhm->capacity) ? 0 : idx + 1;
  }

  return BHM_NONE;
}

void*
bhm_get(struct bhm* bhm, bhm_node node)
{
  if (node == BHM_NONE)
    return 0;

  assertb(bhm, node < bhm->capacity);

  if (bhm->bk[node] == BHM_NONE)
    return 0;

  return at(bhm, node);
}

/* returns NULL if not found */
void*
bhm_find_get(struct bhm* bhm, void* key)
{
  return bhm_get(bhm, bhm_find(bhm, key));
}

void
bhm_remove(struct bhm* bhm, void* key)
{
  bhm_node idx = bhm_find(bhm, key);

  if (idx == BHM_NONE)
    return;

  bhm_node last = idx;

  do {
    if (bhm->bk[idx] < bhm->bk[last] || bhm->bk[idx] == BHM_NONE) {
      bhm->bk[last] = bhm->bk[idx];
      last = idx;
    }

    idx = (idx + 1 > bhm->capacity) ? 0 : idx + 1;
  } while (bhm->bk[last] != BHM_NONE);

  /* TODO: resize down? */
  bhm->size--;

  if (bhm->_policy->min_load_factor != 0.0F &&
      clf(bhm) < bhm->_policy->min_load_factor)
    rehash(bhm, bhm->_policy->alloc(bhm, BHM_SHRINK));
}
