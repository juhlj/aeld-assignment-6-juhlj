#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/syslog.h>
#include <syslog.h>
#include <netinet/in.h>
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
#define aesdlog "/var/tmp/aesdsocketdata"


bool caught_sigint = false;
bool caught_sigterm = false;
void log_err(char *err, int ret) {
	if (ret < 0) {
		syslog(LOG_ERR | LOG_USER, "%s %s\n", err, strerror(errno));
	} else {
		syslog(LOG_ERR, "%s\n", err);
	}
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
int write_file(int aesd_client) {
	int ret, file;
	ssize_t n_wr, n_rd, offset, file_sz;
	char buf[256], *fil_buf;
	memset(buf, 0, sizeof(buf));
	file = open(aesdlog, O_CREAT | O_RDWR | O_APPEND, 0600);
		if (file < 0) {
			log_err("open", -1);
			goto err_fil;
		}
	for (;;) { 
		memset(buf, 0, sizeof(buf));
		n_rd = recv(aesd_client, buf, sizeof(buf), 0);
			if (n_rd < 0) {
				switch(errno) {
					case EINTR:
						goto finish;
					default:
						log_err("recv aesd_client", n_rd);
						goto out; //Could be socket error, not our fault
				}
			}
			if (!n_rd) break;
		offset = 0;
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
	n_wr = send(aesd_client, fil_buf, file_sz, 0);
		if (n_wr < 0) {
			log_err("send sock", n_wr); //This is ok, socket might have disconnected
		}
	free(fil_buf);
	fil_buf = NULL;
out:
	close(aesd_client);
	close(file);
	return 0;

err_malloc:
	free(fil_buf);
	fil_buf = NULL;
err_fil:
	close(file);
	close(aesd_client);
	return -1;
}
int create_dir() {
	DIR *dirp;
	char dirbuf[strlen(aesdlog) + 1];
	if (!(strcpy(dirbuf, aesdlog))) {
		log_err("strcpy", -1);
		exit(1);
	};
	
	char *dir = dirname(dirbuf); //prevent segfault because aesdlog is statically defined and dirname tries to append a 0 at the end, causing segfault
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
void listen_connections(int aesd_sock) {
	int fd;
	char *ip;
	struct sockaddr_in aesd_client;
	socklen_t aesd_client_len = 0;
		while (!caught_sigint && !caught_sigterm) {
			ip = malloc(16);
				if (!ip) {
					log_err("malloc ip, exiting", -1);
					exit(1);
				}
			memset(&aesd_client, 0, sizeof(struct sockaddr_in));
			fd = accept(aesd_sock, (struct sockaddr *)&aesd_client, &aesd_client_len);
				if (fd < 0) {

					log_err("accept", fd);
					if (errno == EINTR) {
						break; //No error but signal was caught
					}
				}
			if (!(inet_ntop(PF_INET, &aesd_client.sin_addr.s_addr, ip, 16))) {
				log_err("inet_ntop", -1);
			} else {
				syslog(LOG_INFO, "%s%s", "Accepted connection from ", ip);	
			}
			if (write_file(fd) < 0) {
				goto out_err;			
			};
			syslog(LOG_INFO, "%s%s", "Closed connection from ", ip);
			free(ip);
			ip = NULL;
			
		}
	if (ip) free(ip);
	close(aesd_sock);
	syslog(LOG_INFO, "%s", "Caught signal, exiting");
	remove(aesdlog);
	exit(0);
out_err:
	free(ip);
	ip = NULL;
	close(aesd_sock);
	remove(aesdlog);
	exit(1);
	
}

void handle_sig(int signal) {
	int errno_saved = errno;
	if (signal == SIGINT) caught_sigint = true;
	if (signal == SIGTERM) caught_sigterm = true;
	errno = errno_saved;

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
	if (create_dir() < 0) {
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
	aesd_sock = socket_create();
		if (aesd_sock < 0) {
			log_err("socket create", aesd_sock);
			exit(1);
		}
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
