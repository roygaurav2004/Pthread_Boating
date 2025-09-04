#define _POSIX_C_SOURCE 200112L

#include <cstdio>
#include <cstdlib>
#include <pthread.h>
#include <unistd.h>
#include <ctime>

typedef struct _semaphore { // struct for the semaphore
    int value;
    pthread_mutex_t mtx;
    pthread_cond_t cv;
} semaphore;

// shared
int m, n;  // Number of boats and visitors
semaphore *boat; // Semaphore for boats
semaphore *rider; // Semaphore for riders
pthread_mutex_t bmtx; // for shared resource
pthread_barrier_t EOS;     // End of session barrier

bool *BA; // boat free                 
int *BC; // visitor id              
int *BT; // visitor riding time                 
pthread_barrier_t *BB; // barrier for boat visitor pair 

int vis_left;    // Counter for remaining visitors
bool all_left;      // Flag to indicate simulation is complete

// Implementation of P operation
void P(semaphore *s) {
    pthread_mutex_lock(&s->mtx);
    s->value--; // decrement
    if (s->value < 0) {
        pthread_cond_wait(&s->cv, &s->mtx);
    }
    pthread_mutex_unlock(&s->mtx);
}

// Implementation of V operation
void V(semaphore *s) {
    pthread_mutex_lock(&s->mtx);
    s->value++; // increment
    if (s->value <= 0) {
        pthread_cond_signal(&s->cv);
    }
    pthread_mutex_unlock(&s->mtx);
}

// boat thread function
void *BTF(void *arg) {
    int boat_idx = *((int *)arg);
    delete (int*)arg;
    
    printf("Boat        %-2d   Ready\n", boat_idx);
    
    pthread_barrier_init(&BB[boat_idx-1], NULL, 2); // boat barrier init to 2
    
    while (true) {
        V(rider); // signal boat availability
        P(boat);  // wait for rider to signal 
        
        pthread_mutex_lock(&bmtx);
        if (all_left) { // check exit
            pthread_mutex_unlock(&bmtx);
            break;
        }
        
        BA[boat_idx-1] = true;          // mark available
        BC[boat_idx-1] = -1;            // wait for a rider to assign 
        pthread_mutex_unlock(&bmtx);
        
        pthread_barrier_wait(&BB[boat_idx-1]); // wait for visitor at barrier
        
        // visitor-boat paired, proceed

        pthread_mutex_lock(&bmtx);
        BA[boat_idx-1] = false;          // mark unavailable
        int ride_time = BT[boat_idx-1];  // get ride time
        int cur_rider = BC[boat_idx-1]; // get visitor id
        pthread_mutex_unlock(&bmtx);
        
        // If all visitors have been served, break the loop
        if (cur_rider == -2) {
            break;
        }
        
        printf("Boat        %-2d   Start of ride for visitor %d\n", boat_idx, cur_rider);
        
        // Simulate the boat ride
        usleep(ride_time * 100000);
        
        printf("Boat        %-2d   End of ride for visitor %d (ride time = %d)\n", boat_idx, cur_rider, ride_time);
        
        pthread_mutex_lock(&bmtx);
        BA[boat_idx-1] = true; // boat available again
        pthread_mutex_unlock(&bmtx);
        
        pthread_mutex_lock(&bmtx);
        if (vis_left == 0 && !all_left) { // last visitor, mark left
            all_left = true;
            pthread_mutex_unlock(&bmtx);
            pthread_barrier_wait(&EOS); // last boat to finish waits on EOS
        }else pthread_mutex_unlock(&bmtx);        
    }
    
    return NULL;
}

// Visitor thread function
void *VTF(void *arg) {
    int vis_id = *((int *)arg);
    delete (int*)arg;
    
    // visit and return time
    int vtime = 30 + rand() % 91;  // 30 to 120 minutes
    int rtime = 15 + rand() % 46;  // 15 to 60 minutes
    
    printf("Visitor     %-2d   Starts sightseeing for %d minutes\n", vis_id, vtime);
    
    // Simulate visiting other attractions
    usleep(vtime * 100000); 
    
    printf("Visitor     %-2d   Ready to ride a boat (ride time = %d)\n", vis_id, rtime);
    
    V(boat); // signal the boat
    P(rider); // wait for signal from boat
    
    int flag_b = -1; // fina a boat
    
    while (flag_b == -1) { // wait for the boat
        pthread_mutex_lock(&bmtx);
        
        for (int i = 0; i < m; i++) { // search for BA[i] =1 and BC[i] = -1
            if (BA[i] && BC[i] == -1) {
                flag_b = i;
                BC[i] = vis_id;
                BT[i] = rtime;
                break;
            }
        }
        
        pthread_mutex_unlock(&bmtx);
        
        if (flag_b == -1) { // no boat found 
            usleep(1000); 
        }
    }
    
    printf("Visitor     %-2d   Finds boat %d\n", vis_id, flag_b+1);
    
    pthread_barrier_wait(&BB[flag_b]); // join the barrier of boat
    
    // Ride the boat
    usleep(rtime*100000);
    
    // Mark departure
    printf("Visitor     %-2d   Leaving\n", vis_id);
    
    // Decrement remaining visitors counter
    pthread_mutex_lock(&bmtx);
    vis_left--;
    
    // If this was the last visitor, signal all waiting boats to end
    if (vis_left == 0) {
        for (int i = 0; i < m; i++) {
            if (!BA[i]) {
                BC[i] = -2;  // signal to indicate termination
            }
        }
    }
    pthread_mutex_unlock(&bmtx);
    
    return NULL;
}

int main(int argc, char *argv[]) {
    if (argc != 3) {
        printf("Usage: %s <number_of_boats> <number_of_visitors>\n", argv[0]);
        return 1;
    }

    m = atoi(argv[1]);
    n = atoi(argv[2]);
    
    if (m < 5 || m > 10 || n < 20 || n > 100) {
        printf("Error: Constraints - 5 <= m <= 10 and 20 <= n <= 100\n");
        return 1;
    }
    
    srand(time(NULL));
    
    // semaphore initialization
    boat = new semaphore{0, PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER};
    rider = new semaphore{0, PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER};
    
    pthread_mutex_init(&bmtx, NULL); // mutex lock
    
    pthread_barrier_init(&EOS, NULL, 2); // eos barrier init
    
    // Allocate memory for shared arrays
    BA = new bool[m];
    BC = new int[m];
    BT = new int[m];
    BB = new pthread_barrier_t[m];
    
    // Initialize shared arrays
    for (int i = 0; i < m; i++) {
        BA[i] = false;
        BC[i] = -1;
        BT[i] = 0;
    }
    
    vis_left = n;
    all_left = false;
    
    pthread_t *thread_b = new pthread_t[m]; // boat threads
    for (int i = 0; i < m; i++) {
        int *new_i = new int;
        *new_i = i + 1;
        pthread_create(&thread_b[i], NULL, BTF, new_i);
    }
    
    pthread_t *thread_v = new pthread_t[n]; // visitor threads
    for (int i = 0; i < n; i++) {
        int *new_i = new int;
        *new_i = i + 1;
        pthread_create(&thread_v[i], NULL, VTF, new_i);
    }
    
    // Wait for all visitor threads to complete
    for (int i = 0; i < n; i++) {
        pthread_join(thread_v[i], NULL);
    }
    
    pthread_barrier_wait(&EOS);
    
    // Signal any remaining boats to terminate
    pthread_mutex_lock(&bmtx);
    all_left = true;
    pthread_mutex_unlock(&bmtx);
    
    int j=0;
    while(j<m){
        V(boat);
        j++;
    }

    j=0;
    while(j<m){
        pthread_join(thread_b[j], NULL);
        j++;
    }

    // Clean up barriers
    j=0;
    while(j<m){
        pthread_barrier_destroy(&BB[j]);
        j++;
    }
    pthread_barrier_destroy(&EOS);

    // cleanup
    pthread_mutex_destroy(&bmtx);
    pthread_mutex_destroy(&boat->mtx);
    pthread_mutex_destroy(&rider->mtx);
    pthread_cond_destroy(&boat->cv);
    pthread_cond_destroy(&rider->cv);
    
    delete boat;
    delete rider;
    delete[] BA;
    delete[] BC;
    delete[] BT;
    delete[] BB;
    delete[] thread_b;
    delete[] thread_v;
    
    return 0;
}
