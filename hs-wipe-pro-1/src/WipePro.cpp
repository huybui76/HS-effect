#include <FFGLSDK.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

using namespace ffglqs;

namespace
{
PluginInfo MakeInfo()
{
	PluginInfo info( "WPW2", "HS Wipe Pro 1" );
	info.description = "Event driven UP/DOWN/RIGHT/LEFT/SHAPE wipes, 13 spread types, 21 shapes, trail, glow, MIDI safe buttons.";
	info.about       = "HS Wipe Pro 1 - FFGL 2.1 effect.";
	info.majorVersion = 2;
	info.minorVersion = 1;
	return info;
}

const int kSlots = 4;
// Button Trigger choices 1..7 deliberately match the manual event indices.
enum Button : unsigned { Default, Up, Down, Right, Left, Shape, All, RandomButton, Stop };
constexpr unsigned kTriggerParam = 0;

float RateForSpeed( float speed )
{
	float r = 2.43f * speed - 0.08f;
	return r < 0.05f ? 0.05f : r;
}
}// namespace

class WipePro : public Effect
{
public:
	WipePro();

	FFResult SetFloatParameter( unsigned int index, float value ) override;
	FFResult Connect() override;
	FFResult Disconnect() override;
	void Update() override;
	FFResult Init() override;
	FFResult Render( ProcessOpenGLStruct* inputTextures ) override;
	void Clean() override;

private:
	void AddHueColor( const std::string& name, float hue, float sat, float alphaDefault );
	void Fire( int dir );
	void Trigger( unsigned button );
	void ClearWipes();
	bool PrepareWipeTexture( GLsizei width, GLsizei height );
	void DrawOutput( const FFGLTextureStruct& input, bool useWipeTexture );
	float Now() const { return timeNow; }

	unsigned firstSpeed = 0;
	bool pendingActivation = false;
	bool manualEvent = false;
	unsigned compositeParam = 0;
	unsigned syncParam = 0;
	unsigned colorModeParam = 0;
	unsigned areaParam = 0;
	unsigned renderSizeParam = 0;
	GLint activeCount = 0;
	ffglex::FFGLShader outputShader;
	GLuint wipeFramebuffer = 0;
	GLuint wipeTexture = 0;
	GLsizei wipeWidth = 0;
	GLsizei wipeHeight = 0;
	float previousPhase = 0.0f;

	float start[ 5 ][ kSlots ];
	int slot[ 5 ];
};

static const char _fragmentShader[] = R"(
uniform vec2 maxUV;

uniform int ActiveCount;
uniform vec3 ActiveWipes[20];
uniform bool WipeOnly;

#define PI 3.14159265359
#define TAU 6.28318530718

float hash11( float p ){ p = fract( p * 0.1031 ); p *= p + 33.33; p *= p + p; return fract( p ); }
float hash21( vec2 p ){ vec3 p3 = fract( vec3( p.xyx ) * 0.1031 ); p3 += dot( p3, p3.yzx + 33.33 ); return fract( ( p3.x + p3.y ) * p3.z ); }
float vnoise( vec2 p )
{
	vec2 i = floor( p ), f = fract( p );
	f = f * f * ( 3.0 - 2.0 * f );
	float a = hash21( i ), b = hash21( i + vec2( 1, 0 ) ), c = hash21( i + vec2( 0, 1 ) ), d = hash21( i + vec2( 1, 1 ) );
	return mix( mix( a, b, f.x ), mix( c, d, f.x ), f.y );
}
float fbm( vec2 p )
{
	float s = 0.0, a = 0.5;
	for( int i = 0; i < 4; i++ )
	{
		s += a * vnoise( p );
		p = p * 2.03 + vec2( 1.7, 9.2 );
		a *= 0.5;
	}
	return s;
}
vec3 hsv2rgb( vec3 c )
{
	vec3 p = abs( fract( c.xxx + vec3( 0.0, 2.0 / 3.0, 1.0 / 3.0 ) ) * 6.0 - 3.0 );
	return c.z * mix( vec3( 1.0 ), clamp( p - 1.0, 0.0, 1.0 ), c.y );
}
vec2 rot2( vec2 p, float a ){ float c = cos( a ), s = sin( a ); return vec2( c * p.x - s * p.y, s * p.x + c * p.y ); }
float ndot( vec2 a, vec2 b ){ return a.x * b.x - a.y * b.y; }
float dot2( vec2 v ){ return dot( v, v ); }
float sdBox( vec2 p, vec2 b ){ vec2 d = abs( p ) - b; return length( max( d, 0.0 ) ) + min( max( d.x, d.y ), 0.0 ); }
float sdStarN( vec2 p, float r, float ri, float n )
{
	float an = PI / n;
	float bn = mod( atan( p.x, p.y ), 2.0 * an ) - an;
	vec2 q   = length( p ) * vec2( cos( bn ), abs( sin( bn ) ) );
	vec2 a   = vec2( ri, 0.0 ), b = r * vec2( cos( an ), sin( an ) );
	vec2 pa = q - a, ba = b - a;
	float h = clamp( dot( pa, ba ) / dot( ba, ba ), 0.0, 1.0 );
	float d = length( pa - ba * h );
	float cr = ba.x * pa.y - ba.y * pa.x;
	return cr > 0.0 ? -d : d;
}
float sdHeartU( vec2 p )
{
	p.x = abs( p.x );
	if( p.y + p.x > 1.0 )
		return length( p - vec2( 0.25, 0.75 ) ) - 0.35355339;
	return sqrt( min( dot2( p - vec2( 0.0, 1.0 ) ), dot2( p - 0.5 * max( p.x + p.y, 0.0 ) ) ) ) * sign( p.x - p.y );
}
float sdTri( vec2 p, vec2 p0, vec2 p1, vec2 p2 )
{
	vec2 e0 = p1 - p0, e1 = p2 - p1, e2 = p0 - p2;
	vec2 v0 = p - p0, v1 = p - p1, v2 = p - p2;
	vec2 pq0 = v0 - e0 * clamp( dot( v0, e0 ) / dot( e0, e0 ), 0.0, 1.0 );
	vec2 pq1 = v1 - e1 * clamp( dot( v1, e1 ) / dot( e1, e1 ), 0.0, 1.0 );
	vec2 pq2 = v2 - e2 * clamp( dot( v2, e2 ) / dot( e2, e2 ), 0.0, 1.0 );
	float s = sign( e0.x * e2.y - e0.y * e2.x );
	vec2 d = min( min( vec2( dot( pq0, pq0 ), s * ( v0.x * e0.y - v0.y * e0.x ) ), vec2( dot( pq1, pq1 ), s * ( v1.x * e1.y - v1.y * e1.x ) ) ), vec2( dot( pq2, pq2 ), s * ( v2.x * e2.y - v2.y * e2.x ) ) );
	return -sqrt( d.x ) * sign( d.y );
}
float sdRhombus( vec2 p, vec2 b )
{
	p = abs( p );
	float h = clamp( ndot( b - 2.0 * p, b ) / dot( b, b ), -1.0, 1.0 );
	float d = length( p - 0.5 * b * vec2( 1.0 - h, 1.0 + h ) );
	return d * sign( p.x * b.y + p.y * b.x - b.x * b.y );
}
float sdTrapezoid( vec2 p, float r1, float r2, float he )
{
	vec2 k1 = vec2( r2, he );
	vec2 k2 = vec2( r2 - r1, 2.0 * he );
	p.x     = abs( p.x );
	vec2 ca = vec2( p.x - min( p.x, ( p.y < 0.0 ) ? r1 : r2 ), abs( p.y ) - he );
	vec2 cb = p - k1 + k2 * clamp( dot( k1 - p, k2 ) / dot2( k2 ), 0.0, 1.0 );
	float s = ( cb.x < 0.0 && ca.y < 0.0 ) ? -1.0 : 1.0;
	return s * sqrt( min( dot2( ca ), dot2( cb ) ) );
}
float sdParallelogram( vec2 p, float wi, float he, float sk )
{
	vec2 e = vec2( sk, he );
	p      = ( p.y < 0.0 ) ? -p : p;
	vec2 w = p - e;
	w.x -= clamp( w.x, -wi, wi );
	vec2 d = vec2( dot( w, w ), -w.y );
	float s = p.x * e.y - p.y * e.x;
	p       = ( s < 0.0 ) ? -p : p;
	vec2 v  = p - vec2( wi, 0.0 );
	v -= e * clamp( dot( v, e ) / dot( e, e ), -1.0, 1.0 );
	d = min( d, vec2( dot( v, v ), wi * he - abs( s ) ) );
	return sqrt( d.x ) * sign( -d.y );
}

float sdShape( vec2 p, vec2 h, int s, int fit )
{
	h         = max( h, vec2( 1e-4 ) );
	float m   = min( h.x, h.y );
	bool boxType = ( s == 0 || s == 3 || s == 5 || s == 17 || s == 18 || s == 19 );
	if( fit == 1 && !boxType )
		p = p / h * m;
	if( s == 0 ) return sdBox( p, h );
	if( s == 1 ) return sdBox( p, vec2( m ) );
	if( s == 2 ) return length( p ) - m;
	if( s == 3 ) return ( length( p / h ) - 1.0 ) * m;
	if( s == 4 ){ float r = m * 1.12; return sdStarN( p + vec2( 0.0, 0.25 * r ), r, r * 0.5, 3.0 ); }
	if( s == 5 ) return sdRhombus( p, h );
	if( s == 6 ) return sdStarN( p, m, m * 0.809017, 5.0 );
	if( s == 7 ) return sdStarN( p, m, m * 0.866025, 6.0 );
	if( s == 8 ) return sdStarN( rot2( p, PI / 8.0 ), m, m * 0.923880, 8.0 );
	if( s == 9 ) return sdStarN( p, m, m * 0.38, 4.0 );
	if( s == 10 ) return sdStarN( p, m, m * 0.42, 5.0 );
	if( s == 11 ) return sdStarN( p, m, m * 0.55, 6.0 );
	if( s == 12 ) return sdStarN( p, m, m * 0.58, 8.0 );
	if( s == 13 ){ vec2 q = p / m * 0.6 + vec2( 0.0, 0.53 ); return sdHeartU( q ) * m / 0.6; }
	if( s == 14 ) return min( sdBox( p, vec2( m, m * 0.3 ) ), sdBox( p, vec2( m * 0.3, m ) ) );
	if( s == 15 ) return abs( length( p ) - m * 0.78 ) - m * 0.22;
	if( s == 16 )
	{
		float sh = sdBox( p - vec2( -0.5 * m, 0.0 ), vec2( 0.5 * m, 0.24 * m ) );
		float hd = sdTri( p, vec2( 0.0, 0.72 * m ), vec2( 0.0, -0.72 * m ), vec2( m, 0.0 ) );
		return min( sh, hd );
	}
	if( s == 17 ) return sdTrapezoid( p, h.x, h.x * 0.55, h.y );
	if( s == 18 ) return sdParallelogram( p, h.x * 0.75, h.y, h.x * 0.25 );
	if( s == 19 ){ float r = 0.3 * m; return sdBox( p, h - r ) - r; }
	if( s == 20 ){ vec2 q = abs( p ) / m; return ( pow( q.x, 0.6667 ) + pow( q.y, 0.6667 ) - 1.0 ) * m * 0.5; }
	return sdBox( p, h );
}

float profile( float behind, float trail, float soft )
{
	if( behind < -soft || behind >= max( trail, 1e-3 ) )
		return 0.0;
	float head = smoothstep( -soft, 0.0, behind );
	float tail = 1.0 - smoothstep( 0.0, max( trail, 1e-3 ), behind );
	return head * pow( tail, 0.8 );
}

float profileE( float behind, float trail, float soft, float unit )
{
	float I = profile( behind, trail, soft );
	for( int e = 1; e <= 8; e++ )
	{
		if( e > int( RippleEchoes + 0.5 ) )
			break;
		float off = float( e ) * ( trail + EchoGap * unit );
		float k   = pow( 0.62, float( e ) );
		I         = max( I, profile( behind - off, trail * 0.6, soft ) * k );
	}
	return I;
}

float cellHash( vec2 c ){ return hash21( c * 1.37 + 11.3 ); }

float spreadLinear( float x, float y, vec2 pxl )
{
	float A = SpreadAmount, f = mix( 1.0, 24.0, SpreadScale );
	float st = time * SpreadMotion * 2.0;
	if( SpreadType < 0.5 ) return x;
	if( SpreadType < 1.5 ) return x + ( fbm( vec2( y * f * 0.6, st * 0.6 ) ) - 0.5 ) * 2.0 * A;
	if( SpreadType < 2.5 ) return x + sin( y * f * TAU * 0.5 + st * 2.0 ) * 0.5 * A;
	if( SpreadType < 3.5 ) return x + ( abs( fract( y * f * 0.5 + st * 0.2 ) - 0.5 ) * 2.0 - 0.5 ) * A;
	if( SpreadType < 4.5 )
	{
		float cs = mix( 6.0, 120.0, SpreadScale );
		vec2 c   = floor( pxl / cs );
		return x + ( cellHash( c ) - 0.5 ) * 2.0 * A;
	}
	if( SpreadType < 5.5 )
	{
		float n = floor( mix( 2.0, 40.0, SpreadScale ) );
		return mix( x, fract( x * n ), clamp( A * 2.0, 0.0, 1.0 ) );
	}
	if( SpreadType < 6.5 )
	{
		float n = floor( mix( 3.0, 64.0, SpreadScale ) );
		return x + hash11( floor( y * n ) * 3.7 + 1.0 ) * A;
	}
	if( SpreadType < 8.5 )
	{
		float n  = floor( mix( 4.0, 80.0, SpreadScale ) );
		float r  = floor( y * n ), tk = floor( st * 6.0 );
		return x + ( hash11( r * 7.1 + tk * 3.3 ) - 0.5 ) * 2.0 * A * step( 0.45, hash11( r * 1.3 + tk ) );
	}
	if( SpreadType < 9.5 ) return x + ( abs( fract( y * f * 0.25 ) - 0.5 ) * 2.0 ) * A;
	if( SpreadType < 10.5 ) return x + fract( y * f * 0.25 + st * 0.1 ) * A;
	if( SpreadType < 12.5 ) return x + sin( y * f * TAU * 0.25 + st * 4.0 + x * 9.0 ) * 0.35 * A;
	return x;
}

float spreadShape( float d, vec2 p, float r, vec2 pxl )
{
	float rmx = 0.5 * min( resolution.x, resolution.y );
	float A  = SpreadAmount * rmx * 0.35;
	float f  = floor( mix( 3.0, 32.0, SpreadScale ) );
	float st = time * SpreadMotion * 2.0;
	float ang = atan( p.y, p.x );
	if( SpreadType < 0.5 ) return d;
	if( SpreadType < 1.5 ) return d + ( fbm( vec2( ang * 1.6 + 7.0, st * 0.6 ) * vec2( mix( 0.6, 4.0, SpreadScale ), 1.0 ) ) - 0.5 ) * 2.0 * A;
	if( SpreadType < 2.5 ) return d + sin( ang * f + st * 2.0 ) * 0.5 * A;
	if( SpreadType < 3.5 ) return d + ( abs( fract( ang / TAU * f ) - 0.5 ) * 2.0 - 0.5 ) * A;
	if( SpreadType < 4.5 )
	{
		float cs = mix( 6.0, 120.0, SpreadScale );
		vec2 c   = floor( pxl / cs );
		return d + ( cellHash( c ) - 0.5 ) * 2.0 * A;
	}
	if( SpreadType < 5.5 )
	{
		float n = floor( mix( 2.0, 40.0, SpreadScale ) );
		float w = rmx / n;
		return mix( d, mod( d, w ) - w, clamp( SpreadAmount * 2.0, 0.0, 1.0 ) );
	}
	if( SpreadType < 6.5 )
	{
		float n = floor( mix( 3.0, 64.0, SpreadScale ) );
		return d + hash11( floor( ( ang / TAU + 0.5 ) * n ) * 3.7 ) * A * 1.5;
	}
	if( SpreadType < 8.5 )
	{
		float n  = floor( mix( 4.0, 80.0, SpreadScale ) );
		float rr = floor( pxl.y / resolution.y * n ), tk = floor( st * 6.0 );
		return d + ( hash11( rr * 7.1 + tk * 3.3 ) - 0.5 ) * 2.0 * A * step( 0.45, hash11( rr * 1.3 + tk ) );
	}
	if( SpreadType < 9.5 ) return d + abs( fract( ang / TAU * f ) - 0.5 ) * 2.0 * A * 1.5;
	if( SpreadType < 10.5 ) return d - ( fract( ang / TAU + st * 0.05 ) ) * A * 2.0;
	if( SpreadType < 12.5 ) return d + sin( ang * f * 0.5 + st * 4.0 + r * 0.02  ) * 0.4 * A;
	return d;
}

float wipeI( vec2 u, int w, float ph )
{
	vec2 m = u;
	if( MirrorMode > 0.5 && MirrorMode < 2.5 )
		m.y = abs( 2.0 * u.y - 1.0 );
	if( MirrorMode > 1.5 )
		m.x = abs( 2.0 * u.x - 1.0 );
	vec2 pxl    = u * resolution;
	float rmx   = 0.5 * min( resolution.x, resolution.y );
	float extra = RippleEchoes > 0.5 ? RippleEchoes * ( Trail + EchoGap ) : 0.0;

	if( w < 4 )
	{
		float x, y;
		if( w == 0 ){ x = m.y; y = m.x; }
		else if( w == 1 ){ x = 1.0 - m.y; y = m.x; }
		else if( w == 2 ){ x = m.x; y = m.y; }
		else { x = 1.0 - m.x; y = m.y; }

		if( int( SpreadType + 0.5 ) == 7 )
		{
			float n  = floor( mix( 4.0, 60.0, SpreadScale ) );
			vec2 cg  = vec2( n, max( 1.0, floor( n * resolution.y / resolution.x ) ) );
			vec2 cu  = u * cg, ci = floor( cu ), cf = fract( cu ) - 0.5;
			vec2 cc  = ( ci + 0.5 ) / cg;
			vec2 mc  = cc;
			if( MirrorMode > 0.5 && MirrorMode < 2.5 )
				mc.y = abs( 2.0 * cc.y - 1.0 );
			if( MirrorMode > 1.5 )
				mc.x = abs( 2.0 * cc.x - 1.0 );
			float xc = w == 0 ? mc.y : ( w == 1 ? 1.0 - mc.y : ( w == 2 ? mc.x : 1.0 - mc.x ) );
			xc += ( cellHash( ci ) - 0.5 ) * SpreadAmount;
			float headPos = ph * ( 1.0 + Trail + Softness + SpreadAmount + extra + 0.3 );
			float b       = headPos - xc;
			float grow    = clamp( b / 0.15, 0.0, 1.0 ) * ( 1.0 - smoothstep( 0.0, max( Trail, 1e-3 ) + 0.15, b - 0.15 ) );
			vec2 cpx      = cf * resolution / cg;
			float hs      = 0.5 * min( resolution.x / cg.x, resolution.y / cg.y ) * grow;
			float dd      = sdShape( cpx, vec2( hs ), int( ShapeType + 0.5 ), 0 );
			return ( 1.0 - smoothstep( -0.75, 0.75, dd ) ) * step( 0.01, grow );
		}

		x = spreadLinear( x, y, pxl );

		if( int( SpreadType + 0.5 ) == 11 )
		{
			vec2 q = u - 0.5;
			q.x *= resolution.x / resolution.y;
			float a0 = w == 0 ? 0.5 : ( w == 1 ? 0.0 : ( w == 2 ? 0.75 : 0.25 ) );
			x        = fract( atan( q.x, q.y ) / TAU + 0.5 + a0 );
		}

		float headPos = ph * ( 1.0 + Trail + Softness + SpreadAmount * ( int( SpreadType + 0.5 ) == 5 ? 0.0 : 1.0 ) + extra );
		return profileE( headPos - x, Trail, Softness, 1.0 );
	}

	vec2 p = pxl - vec2( CenterX, CenterY ) * resolution;
	float r = ph * ( rmx + Trail * length( resolution ) + SpreadAmount * rmx * 0.6 + extra * length( resolution ) );
	p       = rot2( p, ShapeSpin * ph * TAU );

	if( int( SpreadType + 0.5 ) == 11 )
	{
		float a       = fract( atan( p.x, p.y ) / TAU + 0.5 );
		float headPos = ph * ( 1.0 + Trail + Softness + extra );
		return profileE( headPos - a, Trail, Softness, 1.0 );
	}

	int s  = int( ShapeType + 0.5 );
	int spread = int( SpreadType + 0.5 );
	if( s == 2 )
	{
		// The last trailing edge must clear the farthest corner before ph reaches 1.
		vec2 farCorner = ( 0.5 + abs( vec2( CenterX, CenterY ) - 0.5 ) ) * resolution;
		if( DotScreen ) farCorner += vec2( mix( 4.0, 64.0, DotScale ) * 0.5 );
		float margin = SpreadAmount * rmx * 0.35;
		if( spread == 0 || spread == 5 || spread == 10 ) margin = 0.0;
		if( spread == 6 || spread == 9 ) margin *= 1.5;
		if( spread == 7 ) margin = ( 0.30 + SpreadAmount * 0.25 ) * rmx;
		float tail = Trail;
		if( spread != 7 && RippleEchoes >= 0.5 )
			tail = max( tail, floor( RippleEchoes + 0.5 ) * ( Trail + EchoGap ) + 0.6 * Trail );
		r = ph * ( length( farCorner ) + tail * length( resolution ) + margin + 1.0 );
	}
	vec2 h = vec2( r );
	if( s == 0 || s == 3 || s == 5 || s == 17 || s == 18 || s == 19 )
		h = r * vec2( resolution.x / resolution.y, 1.0 );

	float d = sdShape( p, h, s, int( ShapeFit + 0.5 ) );

	if( int( SpreadType + 0.5 ) == 7 )
	{
		float n  = floor( mix( 4.0, 60.0, SpreadScale ) );
		vec2 cg  = vec2( n, max( 1.0, floor( n * resolution.y / resolution.x ) ) );
		vec2 cu  = u * cg, ci = floor( cu ), cf = fract( cu ) - 0.5;
		vec2 cc  = ( ci + 0.5 ) / cg * resolution - vec2( CenterX, CenterY ) * resolution;
		float dc = sdShape( rot2( cc, ShapeSpin * ph * TAU ), h, s, int( ShapeFit + 0.5 ) ) + ( cellHash( ci ) - 0.5 ) * SpreadAmount * rmx * 0.5;
		float L  = Trail * length( resolution );
		float grow = clamp( -dc / ( 0.15 * rmx ), 0.0, 1.0 ) * ( 1.0 - smoothstep( 0.0, L + 0.15 * rmx, -dc - 0.15 * rmx ) );
		float hs = 0.5 * min( resolution.x / cg.x, resolution.y / cg.y ) * grow;
		float dd = sdShape( cf * resolution / cg, vec2( hs ), s, 0 );
		return ( 1.0 - smoothstep( -0.75, 0.75, dd ) ) * step( 0.01, grow ) * step( 0.5, r );
	}

	// Blinds repeats indefinitely. Let the circle's trailing edge clear each band.
	float radial = d;
	d = spreadShape( d, p, length( p ), pxl );
	if( s == 2 && spread == 5 ) d = mix( d, radial, smoothstep( 0.7, 1.0, ph ) );

	float unit = length( resolution );
	return profileE( -d, Trail * unit, max( Softness * unit * 0.25, 1.0 ), unit ) * step( 0.0, r - 0.5 );
}

vec4 colOf( int w )
{
	if( w == 0 ) return UPColor;
	if( w == 1 ) return DOWNColor;
	if( w == 2 ) return RIGHTColor;
	if( w == 3 ) return LEFTColor;
	return SHAPEColor;
}

vec4 layerAt( vec2 u, out float maskI )
{
	vec4 acc = vec4( 0.0 );
	maskI    = 0.0;
	int mode = int( ColorMode + 0.5 );
	for( int k = 0; k < ActiveCount; k++ )
	{
		int w = int( ActiveWipes[k].x );
		// Keep the original GPU phase arithmetic at hard wipe boundaries.
		float ph = ( time - ActiveWipes[k].y ) / ActiveWipes[k].z;
		if( ph < 0.0 || ph > 1.0 )
			continue;
		vec4 cc = ( mode == 1 ) ? colOf( w ) : MainColor;
		float I = clamp( wipeI( u, w, ph ), 0.0, 1.0 ) * cc.a;
		if( I <= 0.0 )
			continue;
		vec3 c = cc.rgb;
		if( mode == 3 )
			c = hsv2rgb( vec3( fract( u.x * 0.6 + u.y * 0.25 + time * 0.1 + float( w ) * 0.2 ), 0.9, 1.0 ) );
		c *= 1.0 + Glow * I * I;
		acc.rgb = c * I + acc.rgb * ( 1.0 - I );
		acc.a   = I + acc.a * ( 1.0 - I );
		maskI   = max( maskI, I );
	}
	return acc;
}

void main()
{
	vec2 uv      = i_uv / maxUV;
	float mI;
	vec4 fx;

	if( DotScreen )
	{
		float cell = mix( 4.0, 64.0, DotScale );
		vec2 px    = uv * resolution;
		vec2 cc    = ( floor( px / cell ) + 0.5 ) * cell;
		vec4 cl    = layerAt( cc / resolution, mI );
		float rad  = cell * 0.5 * 0.95 * sqrt( clamp( cl.a, 0.0, 1.0 ) );
		float dI   = cl.a > 0.0 ? 1.0 - smoothstep( rad - 0.8, rad + 0.8, length( px - cc ) ) : 0.0;
		vec3 cc3   = cl.a > 0.0 ? cl.rgb / cl.a : vec3( 0.0 );
		fx         = vec4( cc3 * dI, dI );
		mI         = dI;
	}
	else
	{
		fx = layerAt( uv, mI );
	}

	fx *= WipeOpacity;
	mI *= WipeOpacity;

	bool maskMode = int( ColorMode + 0.5 ) == 2;
	if( WipeOnly )
	{
		fragColor = maskMode ? vec4( 0.0, 0.0, 0.0, mI ) : fx;
		return;
	}
	if( maskMode )
	{
		fragColor = texture( inputTexture, i_uv ) * mI;
		return;
	}
	bool inputOnly = int( Area + 0.5 ) == 1;
	vec4 src = inputOnly || Composite <= 0.5 ? texture( inputTexture, i_uv ) : vec4( 0.0 );
	if( inputOnly )
		fx *= src.a;
	fragColor = Composite > 0.5 ? fx : fx + src * ( 1.0 - fx.a );
}
)";

// The inexpensive output pass also handles stopped wipes without evaluating the main shader.
static const char _outputShader[] = R"(
#version 410 core
in vec2 i_uv;
out vec4 fragColor;
uniform sampler2D inputTexture;
uniform sampler2D wipeTexture;
uniform vec2 maxUV;
uniform bool useWipeTexture;
uniform bool maskMode;
uniform bool transparent;
uniform bool inputOnly;

void main()
{
	if( !useWipeTexture )
	{
		fragColor = maskMode || transparent ? vec4( 0.0 ) : texture( inputTexture, i_uv );
		return;
	}
	vec4 fx = texture( wipeTexture, i_uv / maxUV );
	if( maskMode )
	{
		fragColor = texture( inputTexture, i_uv ) * fx.a;
		return;
	}
	vec4 src = inputOnly || !transparent ? texture( inputTexture, i_uv ) : vec4( 0.0 );
	if( inputOnly )
		fx *= src.a;
	fragColor = transparent ? fx : fx + src * ( 1.0 - fx.a );
}
)";

FFResult WipePro::Init()
{
	return outputShader.Compile( vertexShaderCode.c_str(), _outputShader ) &&
		shader.FindUniform( "ActiveWipes[0]" ) >= 0 ? FF_SUCCESS : FF_FAIL;
}

void WipePro::Clean()
{
	outputShader.FreeGLResources();
	glDeleteFramebuffers( 1, &wipeFramebuffer );
	glDeleteTextures( 1, &wipeTexture );
	wipeFramebuffer = wipeTexture = 0;
	wipeWidth = wipeHeight = 0;
}

// Called with the scratch framebuffer and texture already bound.
bool WipePro::PrepareWipeTexture( GLsizei width, GLsizei height )
{
	if( wipeWidth == width && wipeHeight == height )
		return true;
	glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_HALF_FLOAT, nullptr );
	glFramebufferTexture2D( GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, wipeTexture, 0 );
	GLint actualWidth = 0, actualHeight = 0;
	glGetTexLevelParameteriv( GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &actualWidth );
	glGetTexLevelParameteriv( GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &actualHeight );
	if( actualWidth != width || actualHeight != height ||
		glCheckFramebufferStatus( GL_DRAW_FRAMEBUFFER ) != GL_FRAMEBUFFER_COMPLETE )
	{
		wipeWidth = wipeHeight = 0;
		return false;
	}
	wipeWidth = width;
	wipeHeight = height;
	return true;
}

void WipePro::DrawOutput( const FFGLTextureStruct& input, bool useWipeTexture )
{
	using namespace ffglex;
	ScopedShaderBinding binding( outputShader.GetGLID() );
	ScopedSamplerActivation sourceUnit( 0 );
	Scoped2DTextureBinding source( input.Handle );
	ScopedSamplerActivation wipeUnit( 1 );
	Scoped2DTextureBinding wipe( useWipeTexture ? wipeTexture : input.Handle );

	const FFGLTexCoords maxCoords = GetMaxGLTexCoords( input );
	outputShader.Set( "maxUV", maxCoords.s, maxCoords.t );
	outputShader.Set( "inputTexture", 0 );
	outputShader.Set( "wipeTexture", 1 );
	outputShader.Set( "useWipeTexture", int( useWipeTexture ) );
	outputShader.Set( "maskMode", int( int( GetFloatParameter( colorModeParam ) + 0.5f ) == 2 ) );
	outputShader.Set( "transparent", int( GetFloatParameter( compositeParam ) > 0.5f ) );
	outputShader.Set( "inputOnly", int( int( GetFloatParameter( areaParam ) + 0.5f ) == 1 ) );
	quad.Draw();
}

FFResult WipePro::Render( ProcessOpenGLStruct* inputTextures )
{
	if( inputTextures->numInputTextures < 1 || !inputTextures->inputTextures[0] )
		return FF_FAIL;

	const FFGLTextureStruct& input = *inputTextures->inputTextures[0];
	if( activeCount == 0 )
	{
		DrawOutput( input, false );
		return FF_SUCCESS;
	}

	shader.Set( "WipeOnly", 0 );
	if( GetFloatParameter( renderSizeParam ) <= 0.5f )
		return Effect::Render( inputTextures );

	GLint viewport[4];
	glGetIntegerv( GL_VIEWPORT, viewport );
	if( viewport[2] <= 4096 && viewport[3] <= 2160 )
		return Effect::Render( inputTextures );

	const double scale = std::min( 4096.0 / viewport[2], 2160.0 / viewport[3] );
	const GLsizei width = std::max( 1, static_cast< int >( std::lround( viewport[2] * scale ) ) );
	const GLsizei height = std::max( 1, static_cast< int >( std::lround( viewport[3] * scale ) ) );
	if( !wipeFramebuffer )
		glGenFramebuffers( 1, &wipeFramebuffer );
	if( !wipeTexture )
	{
		glGenTextures( 1, &wipeTexture );
		ffglex::Scoped2DTextureBinding texture( wipeTexture );
		glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
		glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
		glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
		glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
	}

	GLint previousFramebuffer;
	glGetIntegerv( GL_DRAW_FRAMEBUFFER_BINDING, &previousFramebuffer );
	glBindFramebuffer( GL_DRAW_FRAMEBUFFER, wipeFramebuffer );
	bool prepared = false;
	if( wipeFramebuffer && wipeTexture )
	{
		ffglex::Scoped2DTextureBinding texture( wipeTexture );
		prepared = PrepareWipeTexture( width, height );
	}
	if( prepared )
	{
		const GLboolean blend = glIsEnabled( GL_BLEND );
		const GLboolean scissor = glIsEnabled( GL_SCISSOR_TEST );
		glDisable( GL_BLEND );
		glDisable( GL_SCISSOR_TEST );
		glViewport( 0, 0, width, height );
		shader.Set( "maxUV", 1.0f, 1.0f );
		shader.Set( "WipeOnly", 1 );
		quad.Draw();
		glViewport( viewport[0], viewport[1], viewport[2], viewport[3] );
		if( blend )
			glEnable( GL_BLEND );
		if( scissor )
			glEnable( GL_SCISSOR_TEST );
	}
	glBindFramebuffer( GL_DRAW_FRAMEBUFFER, previousFramebuffer );
	if( !prepared )
		return Effect::Render( inputTextures );

	DrawOutput( input, true );
	return FF_SUCCESS;
}

void WipePro::AddHueColor( const std::string& name, float hue, float sat, float alphaDefault )
{
	AddParam( Param::Create( name, FF_TYPE_HUE, hue ) );
	AddParam( Param::Create( name + " Sat", FF_TYPE_SATURATION, sat ) );
	AddParam( Param::Create( name + " Bri", FF_TYPE_BRIGHTNESS, 1.0f ) );
	AddParam( Param::Create( name + " Alpha", FF_TYPE_ALPHA, alphaDefault ) );
}

void WipePro::Fire( int dir )
{
	int s             = slot[ dir ] % kSlots;
	slot[ dir ]       = ( slot[ dir ] + 1 ) % kSlots;
	start[ dir ][ s ] = Now();
}

void WipePro::ClearWipes()
{
	for( int i = 0; i < 5; ++i )
	{
		slot[ i ] = 0;
		for( float& t : start[ i ] )
			t = -1.0f;
	}
}

void WipePro::Trigger( unsigned button )
{
	if( button >= Up && button <= Shape )
		Fire( button - Up );
	else if( button == All )
	{
		for( int i = 0; i < 5; ++i )
			Fire( i );
	}
	else if( button == RandomButton )
		Fire( rand() % 5 );
	else if( button == Stop )
		ClearWipes();
}

FFResult WipePro::SetFloatParameter( unsigned int index, float value )
{
	if( index >= params.size() || !std::isfinite( value ) )
		return FF_FAIL;
	if( params[ index ]->GetType() == FF_TYPE_OPTION )
	{
		// The SDK indexes the option vector directly, including during preset restore.
		const auto& choices = static_cast< const ParamOption& >( *params[ index ] );
		if( value < 0 || value >= choices.options.size() )
			return FF_FAIL;
	}
	if( index >= Up && index <= Stop && value != 0.0f )
	{
		manualEvent = true;
		Trigger( index );
	}
	return Plugin::SetFloatParameter( index, value );
}

FFResult WipePro::Connect()
{
	// Hosts can restore the selected option after Connect. Read it at draw time.
	pendingActivation = true;
	return FF_SUCCESS;
}

FFResult WipePro::Disconnect()
{
	pendingActivation = manualEvent = false;
	previousPhase = 0.0f;
	ClearWipes();
	return FF_SUCCESS;
}

void WipePro::Update()
{
	// Arena keeps the FFGL instance connected when a playing clip is hit again.
	// Clip Sync runs once from 1 to 0. Only a new clip hit raises it.
	float phase = GetFloatParameter( syncParam );
	if( phase > previousPhase + 0.0001f )
		pendingActivation = true;
	previousPhase = phase;
	if( pendingActivation && !manualEvent )
	{
		unsigned button = static_cast< unsigned >( GetFloatParameter( kTriggerParam ) );
		if( button != Default )
		{
			ClearWipes();
			Trigger( button );
		}
	}
	pendingActivation = manualEvent = false;
	shader.Set( "time", Now() );

	const float now = Now();
	GLfloat wipes[ 20 ][ 3 ];
	activeCount = 0;
	for( int dir = 0; dir < 5; ++dir )
	{
		const float dur = 1.0f / RateForSpeed( GetFloatParameter( firstSpeed + dir ) );
		for( const float started : start[ dir ] )
		{
			if( started < 0.0f )
				continue;
			const float wipePhase = ( now - started ) / dur;
			if( wipePhase < 0.0f || wipePhase > std::nextafter( 1.0f, 2.0f ) )
				continue;
			wipes[ activeCount ][ 0 ] = static_cast< GLfloat >( dir );
			wipes[ activeCount ][ 1 ] = started;
			wipes[ activeCount ][ 2 ] = dur;
			++activeCount;
		}
	}
	shader.Set( "ActiveCount", activeCount );
	if( activeCount > 0 )
		glUniform3fv( shader.FindUniform( "ActiveWipes[0]" ), activeCount, &wipes[0][0] );
}

WipePro::WipePro()
{
	ClearWipes();
	AddParam( ParamOption::Create( "Button Trigger",
		{ { "Default", Default }, { "UP", Up }, { "DOWN", Down }, { "RIGHT", Right },
		  { "LEFT", Left }, { "SHAPE WIPE", Shape }, { "ALL", All }, { "RANDOM", RandomButton } } ) );
	for( const char* name : { "UP", "DOWN", "RIGHT", "LEFT", "SHAPE WIPE", "ALL", "RANDOM", "STOP" } )
		AddParam( ParamEvent::Create( name ) );

	AddParam( ParamOption::Create(
		"Spread Type",
		{ { "Linear", 0.0f },
		  { "Noise", 1.0f },
		  { "Ripple", 2.0f },
		  { "Zigzag", 3.0f },
		  { "Pixel Dissolve", 4.0f },
		  { "Blinds", 5.0f },
		  { "Bars", 6.0f },
		  { "Mosaic", 7.0f },
		  { "Glitch", 8.0f },
		  { "Burst", 9.0f },
		  { "Spiral", 10.0f },
		  { "Clock", 11.0f },
		  { "Wave", 12.0f } } ) );
	AddParam( ParamRange::Create( "Spread Amount", 0.3f, ParamRange::Range( 0.0f, 1.0f ) ) );
	AddParam( ParamRange::Create( "Spread Scale", 0.4f, ParamRange::Range( 0.0f, 1.0f ) ) );
	AddParam( ParamRange::Create( "Spread Motion", 0.3f, ParamRange::Range( 0.0f, 1.0f ) ) );
	AddParam( ParamRange::CreateInteger( "Ripple Echoes", 0, ParamRange::Range( 0.0f, 8.0f ) ) );
	AddParam( ParamRange::Create( "Echo Gap", 0.1f, ParamRange::Range( 0.0f, 1.0f ) ) );

	firstSpeed = params.size();
	AddParam( ParamRange::Create( "UP Speed", 0.5f, ParamRange::Range( 0.0f, 1.0f ) ) );
	AddParam( ParamRange::Create( "DOWN Speed", 0.5f, ParamRange::Range( 0.0f, 1.0f ) ) );
	AddParam( ParamRange::Create( "RIGHT Speed", 0.5f, ParamRange::Range( 0.0f, 1.0f ) ) );
	AddParam( ParamRange::Create( "LEFT Speed", 0.5f, ParamRange::Range( 0.0f, 1.0f ) ) );
	AddParam( ParamRange::Create( "SHAPE Speed", 0.5f, ParamRange::Range( 0.0f, 1.0f ) ) );

	AddParam( ParamOption::Create(
		"Shape Type",
		{ { "Rectangle", 0.0f },
		  { "Square", 1.0f },
		  { "Circle", 2.0f },
		  { "Ellipse", 3.0f },
		  { "Triangle", 4.0f },
		  { "Diamond", 5.0f },
		  { "Pentagon", 6.0f },
		  { "Hexagon", 7.0f },
		  { "Octagon", 8.0f },
		  { "Star 4", 9.0f },
		  { "Star 5", 10.0f },
		  { "Star 6", 11.0f },
		  { "Star 8", 12.0f },
		  { "Heart", 13.0f },
		  { "Cross", 14.0f },
		  { "Ring", 15.0f },
		  { "Arrow", 16.0f },
		  { "Trapezoid", 17.0f },
		  { "Parallelogram", 18.0f },
		  { "Rounded Rect", 19.0f },
		  { "Astroid", 20.0f } },
		2 ) );
	AddParam( ParamOption::Create( "Shape Fit", { { "Keep Ratio", 0.0f }, { "Stretch", 1.0f } } ) );
	AddParam( ParamRange::Create( "Shape Spin", 0.0f, ParamRange::Range( -2.0f, 2.0f ) ) );

	AddParam( ParamRange::Create( "Center X", 0.5f, ParamRange::Range( 0.0f, 1.0f ) ) );
	AddParam( ParamRange::Create( "Center Y", 0.5f, ParamRange::Range( 0.0f, 1.0f ) ) );

	colorModeParam = params.size();
	AddParam( ParamOption::Create(
		"Color Mode",
		{ { "All", 0.0f }, { "Individual", 1.0f }, { "Mask", 2.0f }, { "Rainbow", 3.0f } },
		1 ) );
	AddParam( ParamOption::Create(
		"Mirror Mode",
		{ { "OFF", 0.0f }, { "U/D", 1.0f }, { "L/R", 2.0f }, { "ALL", 3.0f } } ) );

	AddParam( ParamRange::Create( "Trail", 0.6f, ParamRange::Range( 0.0f, 1.0f ) ) );
	AddParam( ParamRange::Create( "Softness", 0.05f, ParamRange::Range( 0.0f, 0.5f ) ) );
	AddParam( ParamRange::Create( "Glow", 0.0f, ParamRange::Range( 0.0f, 1.0f ) ) );
	AddParam( Param::Create( "Dot Screen", FF_TYPE_BOOLEAN, 0.0f ) );
	AddParam( ParamRange::Create( "Dot Scale", 0.5f, ParamRange::Range( 0.0f, 1.0f ) ) );
	areaParam = params.size();
	AddParam( ParamOption::Create( "Area", { { "Full Frame", 0.0f }, { "Input Only", 1.0f } } ) );
	AddParam( ParamRange::Create( "Wipe Opacity", 1.0f, ParamRange::Range( 0.0f, 1.0f ) ) );

	AddHueColor( "Main Color", 0.0f, 1.0f, 1.0f );
	AddHueColor( "UP Color", 0.908333f, 1.0f, 1.0f );
	AddHueColor( "DOWN Color", 0.564103f, 0.65f, 1.0f );
	AddHueColor( "RIGHT Color", 0.65f, 1.0f, 1.0f );
	AddHueColor( "LEFT Color", 0.333333f, 0.9f, 1.0f );
	AddHueColor( "SHAPE Color", 0.166667f, 1.0f, 1.0f );

	compositeParam = params.size();
	AddParam( ParamOption::Create( "Composite", { { "Over Input", 0.0f }, { "Transparent", 1.0f } } ) );
	syncParam = params.size();
	AddParam( ParamRange::Create( "Clip Sync", 0.0f, ParamRange::Range( 0.0f, 1.0f ) ) );
	renderSizeParam = params.size();
	AddParam( ParamOption::Create( "Wipe Resolution", { { "Native", 0.0f }, { "Max 4K", 1.0f } } ) );
	SetFragmentShader( _fragmentShader );

	FFGLLog::LogToHost( "HS Wipe Pro 1 created" );
}

static CFFGLPluginInfo PluginInfo = Effect::CreatePlugin< WipePro >( MakeInfo() );
