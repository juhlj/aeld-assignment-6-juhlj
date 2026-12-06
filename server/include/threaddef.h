#ifndef THREAD_DEF_H
#define THREAD_DEF_H
#include <sys/queue.h>
#define SLIST_FOREACH_SAFE(var, head, field, tvar)			\
	for ((var) = SLIST_FIRST((head));				\
	    (var) && ((tvar) = SLIST_NEXT((var), field), 1);		\
	    (var) = (tvar))
struct node {
	pthread_t thr;
	int fd;
	bool success;
	bool fail;
	char ip[16];
	SLIST_ENTRY(node) nodes;
};
SLIST_HEAD(slisthead, node);
void append_list(struct slisthead *head, struct node *elm);
void install_timer();
#endif
