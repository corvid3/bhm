#include "bhm.h"

#ifndef NULL
#define NULL (0)
#endif

#define assertb(bhm, expr)                                                     \
  if (!(expr))                                                                 \
  ((bhm)->policy.abort((bhm), (bhm)->policy.policy_data, __LINE__))

struct bhm
bhm_create(unsigned node_size,
           unsigned key_offset,
           struct bhm_policy policy,
           bhm_deleter deleter,
           bhm_probe_keycmp keycmp,
           bhm_hasher hasher)
{
  struct bhm out;
  out.ptr = NULL;
  out.bk = NULL;
  out.nodesize = node_size;
  out.key_offset = key_offset;
  out.size = 0;
  out.capacity = 0;
  out.max_size = 0;
  out.hasher = hasher;
  out.deleter = deleter;
  out.keycmp = keycmp;
  out.policy = policy;
  return out;
}

void
bhm_destroy(struct bhm* bhm)
{
  if (bhm->deleter) {
    for (unsigned i = 0; i < bhm->capacity; i++)
      if (bhm->bk[i] != BHM_NONE)
        bhm->deleter(bhm, i);
  }

  bhm->policy.free(bhm, bhm->policy.policy_data, bhm->ptr, bhm->bk);
}

static inline void*
at(struct bhm* bhm, bhm_node idx)
{
  return bhm->ptr + bhm->nodesize * idx;
}

static inline void*
get_key(struct bhm* bhm, void* data)
{
  return (char*)data + bhm->key_offset;
}

static inline unsigned
hashk(struct bhm* bhm, void* key)
{
  unsigned hash = bhm->hasher(key);
  /* -1 is a reserved value */
  if (hash == -1u)
    hash -= 1;
  return hash;
}

bhm_node
bhm_insert(struct bhm* bhm, void* data)
{
  if (bhm->size + 1 >= bhm->max_size) {
    unsigned const old_cap = bhm->capacity;
    struct bhm_allocator_out out =
      bhm->policy.resize(bhm, bhm->policy.policy_data, bhm->ptr, bhm->bk);
    bhm->ptr = out.data_array;
    bhm->bk = out.bk_array;
    bhm->capacity = out.size;
    bhm->max_size = (float)bhm->capacity * bhm->policy.max_load_factor;

    for (unsigned i = old_cap; i < bhm->capacity; i++)
      bhm->bk[i] = BHM_NONE;
  }

  assertb(bhm, bhm->size < bhm->capacity);

  unsigned hash = hashk(bhm, get_key(bhm, data));

  /* linear probing */
  bhm_node idx = hash % bhm->capacity;
  while (bhm->bk[idx] != BHM_NONE) {
    /* replacement algorithm */
    if (bhm->keycmp(get_key(bhm, at(bhm, idx)), get_key(bhm, data)))
      break;

    idx = (idx + 1 > bhm->capacity) ? 0 : idx + 1;
  }

  bhm->bk[idx] = hash;
  __builtin_memcpy(bhm->ptr + (idx * bhm->nodesize), data, bhm->nodesize);
  bhm->size++;

  return idx;
}

bhm_node
bhm_find(struct bhm* bhm, void* key)
{
  assertb(bhm, bhm->size < bhm->capacity);

  unsigned idx = hashk(bhm, key) % bhm->capacity;
  while (bhm->bk[idx] != BHM_NONE) {
    if (bhm->keycmp(key, at(bhm, idx)))
      return idx;

    idx = (idx + 1 > bhm->capacity) ? 0 : idx + 1;
  }

  return BHM_NONE;
}

void*
bhm_get(struct bhm* bhm, bhm_node node)
{
  assertb(bhm, node < bhm->capacity);
  if (node == BHM_NONE)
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
}
