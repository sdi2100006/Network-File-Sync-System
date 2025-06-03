#include "../include/thread_pool.hpp"
#include <pthread.h>


void initialize(job_pool_struct *pool, int bufferSize) {
	pool->start = 0;
	pool->end = -1;
	pool->count = 0;
    pool->jobs = new job_struct[bufferSize];    //maybe use a vector to avoid new
    pool->size = bufferSize;
}

void place(job_pool_struct *pool, job_struct job) {   //add a job to the pool
	pthread_mutex_lock(&mtx);
	while (pool->count >= pool->size) {
        pthread_mutex_lock(&mtx_shut);
        bool tmp_shut = shut;
        pthread_mutex_unlock(&mtx_shut);
		pthread_cond_wait(&cond_nonfull, &mtx);
        pthread_mutex_lock(&mtx_shut);
        tmp_shut = shut;
        pthread_mutex_unlock(&mtx_shut);
        if (tmp_shut == true) {  //if shut is true, we exit the loop
            pthread_mutex_unlock(&mtx);
            return;  //no more jobs to place
        }
	}
	pool->end = (pool->end + 1) % pool->size;
	pool->jobs[pool->end] = job;
	pool->count++;
    pthread_cond_signal(&cond_nonempty);
	pthread_mutex_unlock(&mtx);
}

int obtain(job_pool_struct *pool, job_struct *job) { //get a job from the pool into the *job variable
	pthread_mutex_lock(&mtx);
	while (pool->count <= 0) {  //empty pool
        pthread_mutex_lock(&mtx_shut);
        bool tmp_shut = shut;
        pthread_mutex_unlock(&mtx_shut);
		pthread_cond_wait(&cond_nonempty, &mtx);    //wait for the producer to put a job (check if the producer has more jobs to produce)
        pthread_mutex_lock(&mtx_shut);
        tmp_shut = shut;
        pthread_mutex_unlock(&mtx_shut);
        if (tmp_shut == true) {  //if shut is true, we exit the loop
            pthread_mutex_unlock(&mtx);
            return 0;  //no more jobs to obtain
        }
        pthread_mutex_unlock(&mtx_shut);
	}
	*job = pool->jobs[pool->start]; //get the job from the pool
	pool->start = (pool->start + 1) % pool->size;
	pool->count--;
    pthread_cond_signal(&cond_nonfull);
	pthread_mutex_unlock(&mtx);
	return 1;
}