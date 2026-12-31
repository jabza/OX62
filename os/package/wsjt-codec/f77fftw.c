/* The few old Fortran entries of FFTW that WSJT-X calls. Buildroot's FFTW is built without them. */
#include <fftw3.h>
void sfftw_plan_dft_1d_(fftwf_plan *p, int *n, fftwf_complex *in, fftwf_complex *out, int *sign, unsigned *flags)
{
	*p = fftwf_plan_dft_1d(*n, in, out, *sign, *flags);
}

void sfftw_plan_dft_r2c_1d_(fftwf_plan *p, int *n, float *in, fftwf_complex *out, unsigned *flags)
{
	*p = fftwf_plan_dft_r2c_1d(*n, in, out, *flags);
}

void sfftw_plan_dft_c2r_1d_(fftwf_plan *p, int *n, fftwf_complex *in, float *out, unsigned *flags)
{
	*p = fftwf_plan_dft_c2r_1d(*n, in, out, *flags);
}

void sfftw_execute_(fftwf_plan *p)
{
	fftwf_execute(*p);
}

void sfftw_execute_dft_r2c_(fftwf_plan *p, float *in, fftwf_complex *out)
{
	fftwf_execute_dft_r2c(*p, in, out);
}

void sfftw_destroy_plan_(fftwf_plan *p)
{
	fftwf_destroy_plan(*p);
}
