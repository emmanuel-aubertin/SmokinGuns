// smaller depth fade values maen you still see the cutting line
// but larger ones make the explosion invisible in a corner...
wqfx/dynexp_soft
{

	//	*************************************************
	//	*      explosion of Dynamite	 *
	//	*************************************************
	
	cull none
	entityMergable

	{
		animMap 8 wqfx/dynexp00.tga wqfx/dynexp01.tga wqfx/dynexp02.tga wqfx/dynexp03.tga wqfx/dynexp04.tga wqfx/dynexp05.tga wqfx/dynexp06.tga wqfx/dynexp07.tga 
		blendFunc GL_SRC_ALPHA GL_ONE
		rgbGen wave inverseSawtooth 0 1 0 8
		depthFade 35
	}	
	{
		animMap 8 wqfx/dynexp01.tga wqfx/dynexp02.tga wqfx/dynexp03.tga wqfx/dynexp04.tga wqfx/dynexp05.tga wqfx/dynexp06.tga wqfx/dynexp07.tga wqfx/dynexp08.tga
		blendFunc GL_SRC_ALPHA GL_ONE
		rgbGen wave sawtooth 0 1 0 8
		depthFade 35
	}

}

wqfx/fire_soft
{

	//	*************************************************
	//		      	Fire
	//	*************************************************
	
	cull none
	entityMergable

	{
		animMap 10 wqfx/fire1.tga wqfx/fire2.tga wqfx/fire3.tga wqfx/fire4.tga wqfx/fire5.tga wqfx/fire6.tga wqfx/fire7.tga wqfx/fire8.tga
		blendFunc GL_SRC_ALPHA GL_ONE
		rgbGen wave inverseSawtooth 0 1 0 10
		depthFade 20
	}	
	{
		animMap 10 wqfx/fire2.tga wqfx/fire3.tga wqfx/fire4.tga wqfx/fire5.tga wqfx/fire6.tga wqfx/fire7.tga wqfx/fire8.tga wqfx/fire1.tga
		blendFunc GL_SRC_ALPHA GL_ONE
		rgbGen wave sawtooth 0 1 0 10
		depthFade 20
	}

}
