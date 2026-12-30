#include <asm-generic/errno-base.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <sys/queue.h>
#include <sys/socket.h>
#include <sys/syslog.h>
#include <syslog.h>
#include <netinet/in.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdbool.h>
#include <signal.h>
#include <unistd.h>
#include <errno.h>
#include <sys/stat.h>
#include <arpa/inet.h>
#include <libgen.h>
#include <dirent.h>
#include <pthread.h>
#include "include/threaddef.h"
#ifdef USE_AESD_CHAR_DEVICE
#define USE_AESD_CHAR_DEVICE 1
#endif

#if USE_AESD_CHAR_DEVICE
#define aesdlog "/dev/aesdchar"
#else
#define aesdlog "/var/tmp/aesdsocketdata"
#endif
pthread_mutex_t lock;
bool log_alarm = false;

bool caught_sigint = false;
bool caught_sigterm = false;

void log_err(char *err, int ret) {
	if (ret < 0) {
		syslog(LOG_ERR | LOG_USER, "%s %s\n", err, strerror(errno));
	} else {
		syslog(LOG_ERR, "%s\n", err);
	}
}
void log_time(int log_fd) {
	int ret;
	time_t t;
	struct tm *tm_s;
	ssize_t strf_size, n_wr;
	char buf[256];
	t = time(NULL);
	tm_s = localtime(&t);
		if (!tm_s) {
			log_err("localtime", 0);
			exit(1);
		}
	strf_size = strftime(buf, sizeof(buf), "timestamp:%a, %d %b %Y %T %z\n", tm_s);
		if (!strf_size) {
			log_err("strftime returned 0", 0);
			exit(1);
		}
	ret = pthread_mutex_lock(&lock);
		if (ret < 0) {
			log_err("mutex_lock err", ret);
			return;
		}
	n_wr = write(log_fd, buf, strf_size);
		if (n_wr < 0) {
			log_err("mutex_lock err", n_wr);
			exit(1);
		}
	pthread_mutex_unlock(&lock);
	log_alarm = false;
	return;
	
}
int socket_create() {
	int ret, s, opt;
	struct sockaddr_in aesd_server;
	socklen_t aesd_server_len;
	memset(&aesd_server, 0, sizeof(struct sockaddr_in));
	s = socket(PF_INET, SOCK_STREAM, 0);
		if (s < 0) {
			log_err("socket PF_INET", s);
			return -1;
		}

	opt = 1;
	ret = setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
		if (ret < 0) {
			log_err("socket setsockopt", ret);
			return -1;
		}

	aesd_server.sin_port = htons(9000);
	aesd_server.sin_family = PF_INET;
	aesd_server_len = sizeof(struct sockaddr_in);

	ret = bind(s, (struct sockaddr *)&aesd_server, aesd_server_len);
		if (ret < 0) {
			log_err("bind PF_INET", ret);
			return -1;
		}

	ret = listen(s, 5);
		if (ret < 0) {
			log_err("listen", ret);
			return -1;
		}

	return s;
}
ssize_t file_size(int fd) {
	int ret;
	struct stat st;
	ret = fstat(fd, &st);
		if (ret < 0) {
			log_err("fstat", ret);
			return ret;
		}
	return st.st_size;
}

void write_file(void *arg) {
	struct node *e = (struct node *)arg;
	int ret, file;
	ssize_t n_wr, n_rd, offset, file_sz;
	char buf[256], *fil_buf;
	memset(buf, 0, sizeof(buf));

	ret = pthread_mutex_lock(&lock);
	file = open(aesdlog, O_CREAT | O_RDWR | O_APPEND, 0600);
		if (file < 0) {
			log_err("open", -1);
			goto err_fil;
		}
		if (ret < 0) {
			log_err("mutex_lock err", ret);
			goto out;
		}
		offset = 0;
	for (;;) { 
		memset(buf, 0, sizeof(buf));
		n_rd = recv(e->fd, buf, sizeof(buf), 0);
			if (n_rd < 0) {
				switch(errno) {
					case EINTR:
						if (caught_sigint || caught_sigterm) goto finish;
					default:
						log_err("recv aesd_client", n_rd);
						goto out; //Could be socket error, not our fault
				}
			}
			if (!n_rd) break;


		if (memchr(buf, 0x00, n_rd) || memchr(buf, 0x0a, n_rd)) {
			n_wr = write(file, buf, n_rd);
				if (n_wr < 0) {
					log_err("write", n_wr);
					goto err_fil;
				} 
			goto finish;	
		}
		n_wr = write(file, buf + offset, n_rd);
			if (n_wr < 0) {
				log_err("write", n_wr);
				goto err_fil;
			}

		
	}

finish:

	ret = lseek(file, 0, SEEK_SET);	
		if (ret < 0) {
			log_err("lseek SEEK_SET", ret);
			goto err_fil;
		}
	file_sz = file_size(file);
		if (file_sz < 0) {
			goto err_fil;
		}

	fil_buf = malloc(file_sz);
		if (!fil_buf) {
			log_err("malloc fil_buf", -1);
			goto err_malloc;
		}
	n_rd = read(file, fil_buf, file_sz);
		if (n_rd < 0) {
			log_err("read file", n_rd);
			goto err_malloc;
		}
		if (n_rd != file_sz) {
			log_err("read file size", n_rd);
			goto err_malloc;
		}

	n_wr = send(e->fd, fil_buf, file_sz, 0);
		if (n_wr < 0) {
			log_err("send sock", n_wr); //This is ok, socket might have disconnected
		}
	free(fil_buf);
	fil_buf = NULL; 
out:
	close(file);
	e->success = true;
	pthread_mutex_unlock(&lock);
	return;

err_malloc:
	free(fil_buf);
	fil_buf = NULL;
err_fil:
	close(file);
	close(e->fd);
	e->fail = true;
	pthread_mutex_unlock(&lock);
	return;
}
int create_dir() {
	DIR *dirp;
	char dirbuf[strlen(aesdlog) + 1];
	if (!(strcpy(dirbuf, aesdlog))) {
		log_err("strcpy", -1);
		exit(1);
	};
	
	char *dir = dirname(dirbuf); 
		if (!dir) {
			log_err("dirname fail", 1);
			exit(1);
		}
	dirp = opendir(dir);
	if (!dirp) {
		switch(errno) {
			case ENOENT:
				if (mkdir(dir, 0777) < 0) {
					if (errno == EEXIST) {
						return 0;
					}
					exit(1);
				} 
				break;
			default:
				log_err("failed to opendir", -1);
				exit(1);
		}
	}
	closedir(dirp);
	return 0;
}
int accept_client(int sock, struct sockaddr *client, socklen_t *len) {
	
	return accept(sock, client, len);

}
void listen_connections(int aesd_sock) {
	int ret, log_fd;

	struct sockaddr_in aesd_client;
	socklen_t aesd_client_len = 0;
	struct node *entry, *tmp;
	struct slisthead head;

	if (!USE_AESD_CHAR_DEVICE) {
		install_timer();
	}
	SLIST_INIT(&head);
	if (!USE_AESD_CHAR_DEVICE) {
		log_fd = open(aesdlog, O_CREAT | O_RDWR, 0600);
			if (log_fd < 0) {
				log_err("open log_fd", log_fd);
				exit(1);
			}
	}
		while (!caught_sigint && !caught_sigterm) {
			entry = calloc(1, sizeof(struct node));
				if (!entry) {
					log_err("malloc", -1);
					exit(1);
				}

			memset(&aesd_client, 0, sizeof(struct sockaddr_in));
			append_list(&head, entry);
			while ((entry->fd = accept_client(aesd_sock, (struct sockaddr *)&aesd_client, &aesd_client_len)) < 0) {
				if (errno == EINTR) {

					if (caught_sigint || caught_sigterm) { 
						break;
					} else if (log_alarm && !USE_AESD_CHAR_DEVICE) { 
						log_time(log_fd); 
					}
				}		
			}
						

				if (!(inet_ntop(PF_INET, &aesd_client.sin_addr.s_addr, entry->ip, 16))) {
					log_err("inet_ntop", -1);
				} else {
					syslog(LOG_INFO, "%s%s", "Accepted connection from ", entry->ip);	
				}
			
			ret = pthread_create(&entry->thr, NULL, (void *)write_file, (void *)entry);
				if (ret < 0) {
					log_err("pthread_create", ret);
					goto out_err;			
				}
			SLIST_FOREACH_SAFE(entry, &head, nodes, tmp) {
			
				if (entry->success || entry->fail) {
					syslog(LOG_INFO, "%s%s\n", "Closed connection from ", entry->ip);
					pthread_join(entry->thr, NULL);
					SLIST_REMOVE(&head, entry, node, nodes);
					free(entry);
					entry = NULL;
				}				
			};
			
			entry = NULL;
		};	
	while (!SLIST_EMPTY(&head)) {
		entry = SLIST_FIRST(&head);
		pthread_join(entry->thr, NULL);
		SLIST_REMOVE(&head, entry, node, nodes);
		free(entry);
		entry = NULL;
	}

	close(aesd_sock);
	close(log_fd);
	syslog(LOG_INFO, "%s", "Caught signal, exiting");
	if (!USE_AESD_CHAR_DEVICE) {
		remove(aesdlog);
	}
	pthread_mutex_destroy(&lock);
	exit(0);
out_err:
	while (!SLIST_EMPTY(&head)) {
		entry = SLIST_FIRST(&head);
		pthread_join(entry->thr, NULL);
		SLIST_REMOVE(&head, entry, node, nodes);
		free(entry);
		entry = NULL;
	}

	close(aesd_sock);
	close(log_fd);
	if (!USE_AESD_CHAR_DEVICE) {
		remove(aesdlog);
	}
	pthread_mutex_destroy(&lock);
	exit(1);
	
}
void append_list(struct slisthead *head, struct node *elm) {
	struct node *n, *c;
	if (SLIST_EMPTY(head)) {
		SLIST_INSERT_HEAD(head, elm, nodes);
		return;
	}
	c = SLIST_FIRST(head);
	while ((n = SLIST_NEXT(c, nodes))) {
		c = n;
	}
	SLIST_INSERT_AFTER(c, elm, nodes);

}
void handle_sig(int signal) {
	int errno_saved = errno;
	if (signal == SIGINT) caught_sigint = true;
	if (signal == SIGTERM) caught_sigterm = true;
	if (signal == SIGALRM) log_alarm = true;
	errno = errno_saved;

}
void install_timer() {
	int ret;
	struct itimerval itimer = {0};
	itimer.it_value.tv_sec = 10;
	itimer.it_interval.tv_sec = 10;
	ret = setitimer(ITIMER_REAL, &itimer, NULL);
		if (ret < 0) {
			log_err("setitimer", ret);
		}
	return;

}
int make_daemon() {
	int fd, ret;
	ret = setsid();
		if (ret < 0) {
			log_err("setsid", ret);
			return -1;
		}
	fd = open("/dev/null", O_RDWR);
		if (fd < 0) {
			log_err("open /dev/null", fd);
			return -1;
		}
	ret = dup2(fd, 0);
		if (fd < 0) {
			log_err("dup2", ret);
			return -1;
		}
	ret = dup2(fd, 1);
		if (fd < 0) {
			log_err("dup2", ret);
			return -1;
		}
	ret = dup2(fd, 2);
		if (fd < 0) {
			log_err("dup2", ret);
			return -1;
		}
	ret = chdir("/");
		if (ret < 0) {
			log_err("chdir", ret);
			return -1;
		}	
	close(fd);
	return 0;

}
int main(int argc, char *argv[]) {
	bool do_fork = false;
	pid_t pid;
	int aesd_sock, ret;
	struct sigaction sigact;
	if (create_dir() < 0 && !USE_AESD_CHAR_DEVICE) {
		log_err("create_dir", -1);
		exit(1);
	}


	
	memset(&sigact, 0, sizeof(struct sigaction));
	sigact.sa_handler = handle_sig;
	if (argc > 1) {
		if (strcmp(argv[1], "-d") == 0) {
			do_fork = true;
		}
	}
	ret = sigaction(SIGTERM, (const struct sigaction *)&sigact, NULL);
		if (ret < 0) {
			log_err("sigaction SIGTERM", ret);
		}
	ret = sigaction(SIGINT, (const struct sigaction *)&sigact, NULL);
		if (ret < 0) {
			log_err("sigaction SIGINT", ret);
		}
	ret = sigaction(SIGALRM, (const struct sigaction *)&sigact, NULL);
		if (ret < 0) {
			log_err("sigaction SIGINT", ret);
		}
	aesd_sock = socket_create();
		if (aesd_sock < 0) {
			log_err("socket create", aesd_sock);
			exit(1);
		}

	pthread_mutex_init(&lock, NULL); //Always returns 0


	if (do_fork) {
		pid = fork();
		if (pid < 0) {
			log_err("fork", pid);
			exit(1);
		}
		if (!pid) {
			ret = make_daemon();
				if (ret < 0) {
					log_err("make_daemon", ret);
					exit(1);
				}
			listen_connections(aesd_sock);
		}
	} else {
		listen_connections(aesd_sock);
	}
}
