#include "rf/weapon.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
/* case: seed, steady, difficulty, since, now; place 3, shooter 3, target 3 */
int main(void)
{
    struct {uint32_t seed,steady,difficulty;int32_t since,now;float place[3],shooter[3],target[3];} c;
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);
#endif
    while(fread(&c,sizeof(c),1,stdin)==1) {
        rf_shot_aim aim={{c.place[0],c.place[1],c.place[2]},c.since};rf_random_state random={c.seed};uint32_t missed;
        if(rf_shot_near_miss(&aim,c.shooter,c.target,c.steady,c.difficulty,c.now,&random,&missed))return 1;
        fwrite(&missed,4,1,stdout);fwrite(&random,4,1,stdout);fwrite(&aim,sizeof(aim),1,stdout);
    }
    return 0;
}
