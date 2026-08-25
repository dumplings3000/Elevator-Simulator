#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <sys/time.h>
#include <signal.h>
#include <semaphore.h>

#define N 2
#define F 10

int call_pond[F][F]; // 0 : no request; 1 : waiting; -N : For id=n+1 elevator doing
pthread_mutex_t mutex;
sem_t tick_sem;
int server_socket;

struct TcpThread {
    int connfd;
    char buffer[256];
    char callback[256];
};

struct Elevator{
    int id;             //Elevator ID
    int current_floor;  
    int d;              //Direction
    int target[F];
};

struct Elevator elevators[N];

void display_floor(struct Elevator *elevator){
    printf("[Elevator id : %d] Current floor: %d\n", elevator->id, elevator->current_floor);
}

int max(int a,int b){
    return (a > b) ? a : b;
}

int min(int a,int b){
    return (a < b) ? a : b;
}

void move(struct Elevator *elevator){
    int active_target = -1;
    if (elevator->d == 1) {
        for(int i = (elevator->current_floor - 1); i < F; i++){
            if(elevator->target[i] == 1){
                active_target = i + 1; 
                break;
            }
        }
        if (active_target == -1) {
            int min_dist = 999;
            for (int i = 0; i < F; i++) {
                if (elevator->target[i] == 1) {
                    int dist = abs(i - (elevator->current_floor - 1));
                    if (dist < min_dist) {
                        min_dist = dist;
                        active_target = i + 1;
                    }
                }
            }
        }
    }else if(elevator->d == -1) { 
        for (int i = (elevator->current_floor - 1); i >= 0; i--) {
            if (elevator->target[i] == 1) {
                active_target = i + 1;
                break; 
            }
        }
        if (active_target == -1) {
            int min_dist = 999;
            for (int i = 0; i < F; i++) {
                if (elevator->target[i] == 1) {
                    int dist = abs(i - (elevator->current_floor - 1));
                    if (dist < min_dist) {
                        min_dist = dist;
                        active_target = i + 1;
                    }
                }
            }
        }
    }else{
        int min_dist = 999;
        for (int i = 0; i < F; i++) {
            if (elevator->target[i] == 1) {
                int dist = abs(i - (elevator->current_floor - 1));
                if (dist < min_dist) {
                    min_dist = dist;
                    active_target = i + 1;
                }
            }
        }
    }

    if(active_target > 0 ){
        if(elevator->current_floor < active_target){
            elevator->d = 1;
            elevator->current_floor++;
        }else if(elevator->current_floor > active_target){
            elevator->d = -1;
            elevator->current_floor--;
        }else{
            elevator->target[active_target - 1] = 0;
            for(int j = 0; j < F; j++){
                if(call_pond[(active_target - 1)][j] == -(elevator->id + 1)){
                    elevator->target[j] = 1; 
                    call_pond[(active_target - 1)][j] = 0; 
                }
            }
            int remaining_target = 0;
            for(int i = 0; i < F; i++){
                if(elevator->target[i] == 1) { remaining_target = 1; break; }
            }
            if(!remaining_target) {
                elevator->d = 0;
            }
        }
    }
    display_floor(elevator);
}

void signal_handler(int signum) {
    if (signum == SIGINT) {
        printf("\nCaught SIGINT (Ctrl+C), cleaning up resources...\n");
        pthread_mutex_destroy(&mutex);
        sem_destroy(&tick_sem);
        close(server_socket);
        exit(EXIT_SUCCESS);
    }
}

void timer_handler(int signum){
    sem_post(&tick_sem);
}

void *TCP_thread_handler(void *arg){
    struct TcpThread *thread = (struct TcpThread *)arg;
    while(1){
        if (read(thread->connfd, thread->buffer, sizeof(thread->buffer)) <= 0){
            perror("Error : read()\n");
            close(thread->connfd);
            free(thread);
            return NULL;
        }
        int floor, target;
        if (sscanf(thread->buffer, "%d %d",&floor, &target) == 2) {
            if (floor >= 1 && floor <= F && target >= 1 && target <= F && floor != target) {
                pthread_mutex_lock(&mutex);
                call_pond[(floor-1)][(target-1)] = 1; 

                pthread_mutex_unlock(&mutex);
                sprintf(thread->callback, "Call received from %d to %d\n", floor, target);
                write(thread->connfd, thread->callback, strlen(thread->callback));
            }
        }
    }
}

void *Policy(void *arg){
    while (1) {
        sem_wait(&tick_sem);
        pthread_mutex_lock(&mutex);
        // elevator schedule
        for (int i = 0; i < F; i++) {
            for (int j = 0; j < F; j++) {

                if (call_pond[i][j] > 0) {
                    int call_floor = i + 1;
                    int target_floor = j + 1;
                    int call_dir = (target_floor > call_floor) ? 1 : -1;
                    
                    int best_elevator = -1;
                    int min_cost = 999999;
                    
                    for (int e = 0; e < N; e++) {
                        int cost = 999999;
                        int curr = elevators[e].current_floor;
                        int dir = elevators[e].d;
                        int Return = ((call_floor-curr)*dir < 0)? 1 : 0 ;
                        
                        // Find the Furthest target of elevators[e] 
                        int max_t = curr;
                        int min_t = curr;
                        for (int t = 0; t < F; t++) {
                            if (elevators[e].target[t] == 1) {
                                max_t = max(max_t, t + 1);
                                min_t = min(min_t, t + 1);
                            }
                        }
                        
                        
                        if (dir == 0) {
                            cost = abs(curr - call_floor) + abs(call_floor - target_floor);
                        } 
                        else if (dir == 1) {
                            if (Return) {
                                if (call_dir == 1) { 
                                    if(curr == min_t){
                                        cost = abs(max_t - curr) + abs(max_t - call_floor) + abs(call_floor - target_floor);
                                    }else{
                                        cost = abs(max_t - curr) + abs(max_t - min_t) + abs(call_floor - min_t) + abs(call_floor - target_floor);
                                    }
                                } else { 
                                    cost = abs(max_t - curr) + abs(max_t - call_floor) + abs(call_floor - min(min_t, target_floor));
                                }
                            } else { 
                                if (call_dir == 1) {
                                    if (curr == min_t) {
                                        cost = abs(max(max_t, target_floor) - curr);
                                    } else {
                                        cost = abs(call_floor - curr) + abs(call_floor - max(max_t, target_floor)) + abs(max(max_t, target_floor)-min_t);
                                    } 
                                } else { 
                                    cost = abs(max_t - curr) + abs(max_t - call_floor) + abs(call_floor - min(min_t, target_floor));
                                }
                            }
                        } 
                        else if (dir == -1) {
                            if (Return) {
                                if (call_dir == -1) {
                                    if(curr == max_t){
                                        cost = abs(curr - min_t) + abs(call_floor - min_t) + abs(call_floor - target_floor);
                                    }else{
                                        cost = abs(curr - min_t) + abs(max_t - min_t) + abs(max_t - call_floor) + abs(call_floor - target_floor);
                                    }
                                } else { 
                                    cost = abs(curr - min_t) + abs(call_floor - min_t) + abs(call_floor - max(max_t, target_floor));
                                }
                            } else { 
                                if (call_dir == -1) { 
                                    if (curr == max_t) {
                                        cost = abs(curr - min(min_t, target_floor));
                                    } else {
                                        cost = abs(curr - min(min_t, target_floor)) + abs(max_t - min(min_t, target_floor));
                                    }
                                } else { 
                                    cost = abs(curr - min_t) + abs(call_floor - min_t) + abs(call_floor - max(max_t, target_floor));
                                }
                            }
                        }
                        if (cost < min_cost) {
                            min_cost = cost;
                            best_elevator = e;
                        }
                    }
                    if (best_elevator != -1) {
                        elevators[best_elevator].target[i] = 1;
                        call_pond[i][j] = -(best_elevator + 1);
                    }
                }         
            }
        }
        
        // move elevator
        for (int i = 0; i < N; i++) {
            move(&elevators[i]);
        }
        pthread_mutex_unlock(&mutex);
    }
    return NULL;
}


int main(int argc, char *argv[]){
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        exit(EXIT_FAILURE);
    }
    int port = atoi(argv[1]);

    pthread_mutex_init(&mutex, NULL);
    sem_init(&tick_sem, 0, 0);
    memset(call_pond, 0, sizeof(call_pond));

    for(int i = 0; i < N; i++){
        elevators[i].id = i;             
        elevators[i].current_floor = 1;  
        elevators[i].d = 0;              
        memset(elevators[i].target, 0, sizeof(elevators[i].target));
    }

    // create timer
    struct itimerval timer;
    timer.it_value.tv_sec = 1;
    timer.it_value.tv_usec = 0;
    timer.it_interval.tv_sec = 1;
    timer.it_interval.tv_usec = 0;
    setitimer(ITIMER_REAL, &timer, NULL);
    // timer handler create
    struct sigaction sa;
    memset(&sa, 0, sizeof(struct sigaction));
    sa.sa_handler = timer_handler;
    sigaction(SIGALRM, &sa, NULL);

    signal(SIGINT, signal_handler);
    
    // create Policy thread
    pthread_t policy_thread;
    if (pthread_create(&policy_thread, NULL, Policy, NULL) != 0) {
        perror("Failed to create thread");
        exit(EXIT_FAILURE);
    }
    pthread_detach(policy_thread);

    //socket
    int client_socket;
    struct sockaddr_in server, client;
    socklen_t client_len = sizeof(struct sockaddr_in);
    // Define server struct variable
    server.sin_family = AF_INET;
    server.sin_addr.s_addr = INADDR_ANY;
    server.sin_port = htons(port);
    // create socket
    server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket == -1) {
        perror("Could not create socket");
        exit(EXIT_FAILURE);
    }

    int optval = 1;
    setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval));
    // Bind
    if (bind(server_socket, (struct sockaddr *)&server, sizeof(server)) < 0) {
        perror("Bind failed");
        close(server_socket);
        exit(EXIT_FAILURE);
    }
    // Listen 
    listen(server_socket, 10);
    printf("Server listening on port %d\n", port);

    while ((client_socket = accept(server_socket, (struct sockaddr *)&client, &client_len))) {
        pthread_t client_thread;
        struct TcpThread *new_thread = malloc(sizeof(struct TcpThread));
        if (new_thread == NULL) {
            perror("Failed to allocate memory for new thread");
            close(client_socket);
            continue;
        }
        new_thread->connfd = client_socket;
        memset(new_thread->buffer, 0, sizeof(new_thread->buffer));
        memset(new_thread->callback, 0, sizeof(new_thread->callback));

        if (pthread_create(&client_thread, NULL, TCP_thread_handler, (void *)new_thread) != 0) {
            perror("Could not create thread");
            free(new_thread);
            close(client_socket);
            continue;
        }
        pthread_detach(client_thread);
    }

    if (client_socket < 0) {
        perror("Accept failed");
        close(server_socket);
        exit(EXIT_FAILURE);
    }
    close(server_socket);
    printf("Server closed\n");
    return 0;
}