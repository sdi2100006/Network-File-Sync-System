#pragma once
#include "../include/types.hpp"

using namespace std;

typedef struct job_pool {
	job_struct* jobs;       //maybe use a vector
	int start;
	int end;
	int count;
    int size;
} job_pool_struct;

/*Globals used by the thread pool*/
extern pthread_mutex_t mtx;
extern pthread_cond_t cond_nonempty;
extern pthread_cond_t cond_nonfull;
extern pthread_mutex_t mtx_shut;
extern bool shut;

void initialize(job_pool_struct *pool, int bufferSize);

void place(job_pool_struct *pool, job_struct job);

int obtain(job_pool_struct *pool, job_struct *job);